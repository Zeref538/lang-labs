package dev.zeref.applications;

import java.time.Instant;
import java.time.temporal.ChronoUnit;
import java.util.List;
import java.util.stream.Stream;

import org.springframework.data.annotation.Id;
import org.springframework.data.annotation.Version;

/** One job application and every step it went through. The version makes two edits at once impossible. */
public record Application(@Id Long id, @Version Integer version, String company, String role, String link,
		Status status, List<Step> step) {

	public record Step(Status status, Instant happenedAt) {
		static Step now(Status status) {
			return new Step(status, Instant.now().truncatedTo(ChronoUnit.MILLIS));
		}
	}

	static Application start(String company, String role, String link) {
		return new Application(null, null, company.strip(), role.strip(), link, Status.SAVED, List.of(Step.now(Status.SAVED)));
	}

	Application moveTo(Status to) {
		if (!status.next().contains(to)) throw new BadMove(status, to);
		return new Application(id, version, company, role, link, to, Stream.concat(step.stream(), Stream.of(Step.now(to))).toList());
	}

	static class BadMove extends RuntimeException {
		BadMove(Status from, Status to) {
			super("%s cannot become %s. Allowed next: %s".formatted(from, to, from.next().stream().sorted().toList()));
		}
	}
}
