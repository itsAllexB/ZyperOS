-- A bug's logs open to a developer whose GitHub account is 30 days old, or
-- whom a maintainer let in (people.logs_ok); and who downloaded each log,
-- for the one who sent it (log_reads)
ALTER TABLE people ADD COLUMN logs_ok INTEGER NOT NULL DEFAULT 0;
CREATE TABLE log_reads (
  key TEXT NOT NULL,
  person_id INTEGER NOT NULL REFERENCES people(id),
  at INTEGER NOT NULL,
  PRIMARY KEY (key, person_id)
);
