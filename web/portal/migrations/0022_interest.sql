-- Interested: a developer marks an item they would like to work on. Public
-- (the item names who is looking), no limit, no status change; a claim by
-- the same person clears it
CREATE TABLE interest (
  request_id INTEGER NOT NULL REFERENCES requests(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  created_at INTEGER NOT NULL,
  PRIMARY KEY (request_id, person_id)
);
CREATE INDEX interest_person ON interest(person_id);
