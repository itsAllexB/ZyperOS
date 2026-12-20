-- Sign in with Google and Apple too. SQLite cannot change a CHECK, so the
-- table is made again with the wider list and the same rows.
CREATE TABLE identities_new (
  provider TEXT NOT NULL CHECK (provider IN ('discord', 'github', 'email', 'google', 'apple')),
  provider_id TEXT NOT NULL,
  person_id INTEGER NOT NULL REFERENCES people(id),
  login TEXT,
  PRIMARY KEY (provider, provider_id)
);
INSERT INTO identities_new (provider, provider_id, person_id, login) SELECT provider, provider_id, person_id, login FROM identities;
DROP TABLE identities;
ALTER TABLE identities_new RENAME TO identities;
CREATE INDEX identities_person ON identities(person_id);
