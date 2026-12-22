package dev.zeref.applications;

import java.util.List;

import org.springframework.data.domain.Pageable;
import org.springframework.data.jdbc.repository.query.Query;
import org.springframework.data.repository.ListCrudRepository;

interface Applications extends ListCrudRepository<Application, Long> {

	List<Application> findAllByOrderByIdDesc(Pageable page);

	List<Application> findAllByStatusOrderByIdDesc(Status status, Pageable page);

	@Query("SELECT status, COUNT(*) AS total FROM application GROUP BY status")
	List<Count> countByStatus();

	@Query("SELECT COUNT(DISTINCT application) FROM step WHERE status = :status")
	long everReached(Status status);

	record Count(Status status, long total) {}
}
