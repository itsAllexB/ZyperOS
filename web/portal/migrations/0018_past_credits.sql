-- Help from before the Board, as the release notes credit it: who reported a
-- bug, asked for an idea or ported something, in which release. Each credit
-- becomes bones when its person signs in with that account (given_to).
CREATE TABLE past_credits (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  provider TEXT NOT NULL CHECK (provider IN ('discord', 'github')),
  provider_id TEXT NOT NULL,
  release TEXT NOT NULL,
  kind TEXT NOT NULL CHECK (kind IN ('bug', 'idea', 'code')),
  item TEXT NOT NULL,
  given_to INTEGER REFERENCES people(id),
  UNIQUE (provider, provider_id, release, item)
);
CREATE INDEX past_credits_account ON past_credits(provider, provider_id);
