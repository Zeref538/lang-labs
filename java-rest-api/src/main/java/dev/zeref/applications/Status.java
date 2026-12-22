package dev.zeref.applications;

import java.util.Set;

/** Where an application stands, and where it may go from there. */
public enum Status {
	SAVED, APPLIED, INTERVIEW, OFFER, ACCEPTED, REJECTED, WITHDRAWN;

	public Set<Status> next() {
		return switch (this) {
			case SAVED -> Set.of(APPLIED, WITHDRAWN);
			case APPLIED -> Set.of(INTERVIEW, OFFER, REJECTED, WITHDRAWN);
			case INTERVIEW -> Set.of(INTERVIEW, OFFER, REJECTED, WITHDRAWN); // a second round is normal
			case OFFER -> Set.of(ACCEPTED, REJECTED, WITHDRAWN);
			case ACCEPTED, REJECTED, WITHDRAWN -> Set.of();
		};
	}
}
