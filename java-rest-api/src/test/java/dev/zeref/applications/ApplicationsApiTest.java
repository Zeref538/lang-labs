package dev.zeref.applications;

import static org.assertj.core.api.Assertions.assertThat;

import java.util.List;
import java.util.Map;
import java.util.concurrent.Callable;
import java.util.concurrent.Executors;
import java.util.stream.Collectors;
import java.util.stream.IntStream;
import java.util.stream.Stream;

import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.EnumSource;
import org.junit.jupiter.params.provider.ValueSource;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.boot.test.context.SpringBootTest.WebEnvironment;
import org.springframework.boot.test.web.server.LocalServerPort;
import org.springframework.http.MediaType;
import org.springframework.test.web.servlet.client.RestTestClient;

/** Starts the real server on a free port and talks to it over HTTP. */
@SpringBootTest(webEnvironment = WebEnvironment.RANDOM_PORT, properties = "spring.datasource.url=jdbc:hsqldb:mem:test")
class ApplicationsApiTest {

	@LocalServerPort int port;
	@Autowired Applications applications;
	RestTestClient http;

	@BeforeEach
	void clean() {
		applications.deleteAll();
		http = RestTestClient.bindToServer().baseUrl("http://127.0.0.1:" + port).build();
	}

	RestTestClient.ResponseSpec post(String path, String json) {
		return http.post().uri(path).contentType(MediaType.APPLICATION_JSON).body(json).exchange();
	}

	Application add(String company) {
		return post("/applications", "{\"company\":\"%s\",\"role\":\"AI Intern\"}".formatted(company))
				.expectStatus().isCreated().expectBody(Application.class).returnResult().getResponseBody();
	}

	RestTestClient.ResponseSpec move(Application a, Status to) {
		return post("/applications/%d/status".formatted(a.id()), "{\"status\":\"%s\"}".formatted(to));
	}

	@Test
	void keepsWhatWasSentAndSaysWhereItIs() {
		for (String link : List.of("https://example.com/" + "x".repeat(480), "http://example.com/job")) {
			var made = post("/applications", "{\"company\":\" Acme \",\"role\":\" AI Intern \",\"link\":\"%s\"}".formatted(link))
					.expectStatus().isCreated().returnResult(Application.class);
			var a = http.get().uri(made.getResponseHeaders().getLocation()).exchange().expectStatus().isOk()
					.expectBody(Application.class).returnResult().getResponseBody();
			assertThat(List.of(a.company(), a.role(), a.link())).containsExactly("Acme", "AI Intern", link);
		}
	}

	/** There is no login, so the shipped settings must keep other computers out. */
	@Test
	void onlyThisComputerMayCall(@Value("${server.address}") String address) {
		assertThat(address).isEqualTo("127.0.0.1");
	}

	@Test
	void keepsTheWholeHistory() {
		var a = add("  Acme ");
		assertThat(a.company()).isEqualTo("Acme");
		for (Status s : List.of(Status.APPLIED, Status.INTERVIEW, Status.INTERVIEW, Status.OFFER, Status.ACCEPTED))
			move(a, s).expectStatus().isOk();
		var now = http.get().uri("/applications/" + a.id()).exchange().expectStatus().isOk()
				.expectBody(Application.class).returnResult().getResponseBody();
		assertThat(now.status()).isEqualTo(Status.ACCEPTED);
		assertThat(now.step()).extracting(Application.Step::status).containsExactly(Status.SAVED, Status.APPLIED,
				Status.INTERVIEW, Status.INTERVIEW, Status.OFFER, Status.ACCEPTED);
		assertThat(now.step().getFirst()).isEqualTo(a.step().getFirst());
		assertThat(now.step()).extracting(Application.Step::happenedAt).isSorted();
	}

	/** All 49 pairs, against a list written by hand here and not read from Status. */
	@ParameterizedTest
	@EnumSource(Status.class)
	void onlyAllowedMovesWork(Status from) {
		var allowed = Map.of("SAVED", "APPLIED WITHDRAWN", "APPLIED", "INTERVIEW OFFER REJECTED WITHDRAWN", "INTERVIEW",
				"INTERVIEW OFFER REJECTED WITHDRAWN", "OFFER", "ACCEPTED REJECTED WITHDRAWN");
		for (Status to : Status.values()) {
			var a = applications.save(new Application(null, null, "Acme", "Intern", null, from, List.of()));
			boolean ok = List.of(allowed.getOrDefault(from.name(), "").split(" ")).contains(to.name());
			var reply = move(a, to).expectStatus().isEqualTo(ok ? 200 : 409);
			if (!ok) // the error must name every move that would have worked
				assertThat(reply.returnResult(String.class).getResponseBody()).contains("Allowed next")
						.contains(allowed.getOrDefault(from.name(), "").split(" "));
			assertThat(applications.findById(a.id()).orElseThrow().status()).isEqualTo(ok ? to : from);
		}
	}

	@Test
	void fiftyAtOnceOnlyOneWins() throws Exception {
		var a = add("Acme");
		try (var pool = Executors.newFixedThreadPool(50)) {
			Callable<Integer> apply = () -> move(a, Status.APPLIED).returnResult(String.class).getStatus().value();
			var codes = pool.invokeAll(IntStream.range(0, 50).mapToObj(i -> apply).toList()).stream().map(f -> f.resultNow())
					.collect(Collectors.groupingBy(c -> c, Collectors.counting()));
			assertThat(codes).isEqualTo(Map.of(200, 1L, 409, 49L));
		}
		assertThat(applications.findById(a.id()).orElseThrow().step()).hasSize(2);
	}

	/** The rule above can stop late callers by itself, so this one forces two edits of the same version. */
	@Test
	void anEditOfAnOldCopyIsRefused() {
		var old = add("Acme").moveTo(Status.APPLIED);
		applications.save(old);
		org.assertj.core.api.Assertions.assertThatExceptionOfType(org.springframework.dao.OptimisticLockingFailureException.class)
				.isThrownBy(() -> applications.save(old));
	}

	@ParameterizedTest
	@ValueSource(strings = { "{}", "{\"company\":\" \",\"role\":\"x\"}", "{\"company\":\"x\"}", "not json", "",
			"{\"company\":\"x\",\"role\":\"y\",\"link\":\"javascript:alert(1)\"}" })
	void refusesBadInput(String json) {
		post("/applications", json).expectStatus().isBadRequest();
		assertThat(applications.count()).isZero();
	}

	@Test
	void refusesTooLongNamesAndUnknownStatus() {
		post("/applications", "{\"company\":\"%s\",\"role\":\"y\"}".formatted("x".repeat(101))).expectStatus().isBadRequest();
		post("/applications", "{\"company\":\"x\",\"role\":\"%s\"}".formatted("y".repeat(101))).expectStatus().isBadRequest();
		post("/applications", "{\"company\":\"x\",\"role\":\"y\",\"link\":\"https://%s\"}".formatted("z".repeat(493)))
				.expectStatus().isBadRequest();
		var a = add("x".repeat(100));
		post("/applications/%d/status".formatted(a.id()), "{\"status\":\"HIRED\"}").expectStatus().isBadRequest();
		post("/applications/%d/status".formatted(a.id()), "{}").expectStatus().isBadRequest();
	}

	@Test
	void treatsSqlAsPlainText() {
		String evil = "'); DROP TABLE step; --";
		assertThat(add(evil).company()).isEqualTo(evil);
		http.get().uri("/applications?status={s}", "SAVED' OR '1'='1").exchange().expectStatus().isBadRequest();
		assertThat(applications.count()).isOne();
	}

	@Test
	void listsNewestFirstInPages() {
		var ids = Stream.of("A", "B", "C").map(this::add).toList();
		move(ids.get(1), Status.APPLIED);
		assertThat(list("/applications")).containsExactly("C", "B", "A");
		assertThat(list("/applications?size=2&page=1")).containsExactly("A");
		assertThat(list("/applications?status=SAVED")).containsExactly("C", "A");
		assertThat(list("/applications?status=OFFER")).isEmpty();
		for (String bad : List.of("size=0", "size=101", "page=-1", "status=NOPE", "size=x"))
			http.get().uri("/applications?" + bad).exchange().expectStatus().isBadRequest();
		for (int i = 3; i < 21; i++) add("more");
		assertThat(list("/applications")).hasSize(20);
	}

	List<String> list(String uri) {
		return Stream.of(http.get().uri(uri).exchange().expectStatus().isOk().expectBody(Application[].class).returnResult()
				.getResponseBody()).map(Application::company).toList();
	}

	@Test
	void countsWhereThingsStandAndHowFarTheyGot() {
		add("saved");
		var rejected = add("rejected after an interview");
		for (Status s : List.of(Status.APPLIED, Status.INTERVIEW, Status.INTERVIEW, Status.REJECTED)) move(rejected, s);
		move(add("applied"), Status.APPLIED);
		http.get().uri("/applications/summary").exchange().expectStatus().isOk().expectBody().json("""
				{"now":{"SAVED":1,"APPLIED":1,"INTERVIEW":0,"OFFER":0,"ACCEPTED":0,"REJECTED":1,"WITHDRAWN":0},
				 "applied":2,"interviewed":1,"offered":0}""");
	}

	@Test
	void deletesAndSaysWhenNothingIsThere() {
		var a = add("Acme");
		var other = add("Other");
		http.delete().uri("/applications/" + a.id()).exchange().expectStatus().isNoContent();
		http.get().uri("/applications/" + a.id()).exchange().expectStatus().isNotFound();
		http.delete().uri("/applications/" + a.id()).exchange().expectStatus().isNotFound();
		move(a, Status.APPLIED).expectStatus().isNotFound();
		assertThat(applications.findAll()).containsExactly(other);
	}
}
