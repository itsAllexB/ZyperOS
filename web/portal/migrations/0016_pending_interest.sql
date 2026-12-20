-- Votes and follows from the old Discord threads and GitHub issues, waiting
-- for each person: given at their first sign-in with that account (a
-- reaction: a vote and a follow; a reply: a follow)
CREATE TABLE pending_interest (
  request_id INTEGER NOT NULL REFERENCES requests(id),
  provider TEXT NOT NULL CHECK (provider IN ('discord', 'github')),
  provider_id TEXT NOT NULL,
  vote INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (request_id, provider, provider_id)
);
CREATE INDEX pending_interest_who ON pending_interest(provider, provider_id);
