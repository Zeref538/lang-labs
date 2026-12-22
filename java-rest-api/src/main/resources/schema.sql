CREATE TABLE IF NOT EXISTS application (
    id      BIGINT GENERATED ALWAYS AS IDENTITY (START WITH 1) PRIMARY KEY,
    version INT          NOT NULL,
    company VARCHAR(100) NOT NULL,
    role    VARCHAR(100) NOT NULL,
    link    VARCHAR(500),
    status  VARCHAR(20)  NOT NULL
);
-- serves GET /applications?status=
CREATE INDEX IF NOT EXISTS application_by_status ON application (status, id);

CREATE TABLE IF NOT EXISTS step (
    application     BIGINT NOT NULL REFERENCES application (id) ON DELETE CASCADE,
    application_key INT    NOT NULL,
    status          VARCHAR(20) NOT NULL,
    happened_at     TIMESTAMP(3) WITH TIME ZONE NOT NULL,
    PRIMARY KEY (application, application_key)
);
