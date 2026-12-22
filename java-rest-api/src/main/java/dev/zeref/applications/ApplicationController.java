package dev.zeref.applications;

import java.net.URI;
import java.util.EnumMap;
import java.util.List;
import java.util.Map;

import dev.zeref.applications.Application.BadMove;
import jakarta.validation.Valid;
import jakarta.validation.constraints.Max;
import jakarta.validation.constraints.Min;
import jakarta.validation.constraints.NotBlank;
import jakarta.validation.constraints.NotNull;
import jakarta.validation.constraints.Pattern;
import jakarta.validation.constraints.Size;
import org.springframework.dao.ConcurrencyFailureException;
import org.springframework.data.domain.PageRequest;
import org.springframework.http.HttpStatus;
import org.springframework.http.ProblemDetail;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.DeleteMapping;
import org.springframework.web.bind.annotation.ExceptionHandler;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestBody;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.ResponseStatus;
import org.springframework.web.bind.annotation.RestController;
import org.springframework.web.server.ResponseStatusException;

@RestController
@RequestMapping("/applications")
class ApplicationController {

	record NewApplication(@NotBlank @Size(max = 100) String company, @NotBlank @Size(max = 100) String role,
			@Size(max = 500) @Pattern(regexp = "https?://\\S+", message = "must start with http:// or https://") String link) {}

	record Move(@NotNull Status status) {}

	record Summary(Map<Status, Long> now, long applied, long interviewed, long offered) {}

	private final Applications applications;

	ApplicationController(Applications applications) {
		this.applications = applications;
	}

	@PostMapping
	ResponseEntity<Application> add(@Valid @RequestBody NewApplication body) {
		Application saved = applications.save(Application.start(body.company(), body.role(), body.link()));
		return ResponseEntity.created(URI.create("/applications/" + saved.id())).body(saved);
	}

	@GetMapping
	List<Application> list(@RequestParam(required = false) Status status, @RequestParam(defaultValue = "0") @Min(0) int page,
			@RequestParam(defaultValue = "20") @Min(1) @Max(100) int size) {
		var which = PageRequest.of(page, size);
		return status == null ? applications.findAllByOrderByIdDesc(which) : applications.findAllByStatusOrderByIdDesc(status, which);
	}

	@GetMapping("/{id}")
	Application one(@PathVariable long id) {
		return applications.findById(id)
				.orElseThrow(() -> new ResponseStatusException(HttpStatus.NOT_FOUND, "No application " + id));
	}

	@PostMapping("/{id}/status")
	Application move(@PathVariable long id, @Valid @RequestBody Move body) {
		return applications.save(one(id).moveTo(body.status()));
	}

	@DeleteMapping("/{id}")
	@ResponseStatus(HttpStatus.NO_CONTENT)
	void delete(@PathVariable long id) {
		applications.delete(one(id));
	}

	@GetMapping("/summary")
	Summary summary() {
		Map<Status, Long> now = new EnumMap<>(Status.class);
		for (Status s : Status.values()) now.put(s, 0L);
		applications.countByStatus().forEach(c -> now.put(c.status(), c.total()));
		return new Summary(now, applications.everReached(Status.APPLIED), applications.everReached(Status.INTERVIEW),
				applications.everReached(Status.OFFER));
	}

	@ExceptionHandler
	ProblemDetail badMove(BadMove e) {
		return ProblemDetail.forStatusAndDetail(HttpStatus.CONFLICT, e.getMessage());
	}

	@ExceptionHandler
	ProblemDetail changedMeanwhile(ConcurrencyFailureException e) {
		return ProblemDetail.forStatusAndDetail(HttpStatus.CONFLICT, "Someone else changed this application first. Read it again.");
	}
}
