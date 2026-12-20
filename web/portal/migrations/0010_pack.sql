-- Trust, rc test runs, bones and toys, Zyper's shout-outs and the Founding Pack.

-- When a person's votes and bones start to count (NULL: not known yet).
-- Kept from their accounts' ages and their time on our Discord (src/trust.js).
ALTER TABLE people ADD COLUMN github_created_at INTEGER;
ALTER TABLE people ADD COLUMN discord_joined_at INTEGER;
ALTER TABLE people ADD COLUMN seasoned_at INTEGER;
ALTER TABLE people ADD COLUMN shoutouts INTEGER NOT NULL DEFAULT 1;
-- The rank role Zyper last gave on Discord, so it can swap it
ALTER TABLE people ADD COLUMN rank_role TEXT;
-- A maintainer's mark: this bug was a crash someone found
ALTER TABLE requests ADD COLUMN crash INTEGER NOT NULL DEFAULT 0;

-- An rc's tests
CREATE TABLE runs (
  version TEXT PRIMARY KEY,
  created_at INTEGER NOT NULL
);
CREATE TABLE tests (
  id INTEGER PRIMARY KEY,
  version TEXT NOT NULL REFERENCES runs(version),
  n INTEGER NOT NULL,
  title TEXT NOT NULL,
  body TEXT NOT NULL DEFAULT '',
  handhelds TEXT NOT NULL DEFAULT 'all',
  UNIQUE (version, n)
);
-- One person's report for one handheld on one rc
CREATE TABLE reports (
  id INTEGER PRIMARY KEY,
  version TEXT NOT NULL REFERENCES runs(version),
  person_id INTEGER NOT NULL REFERENCES people(id),
  handheld TEXT NOT NULL,
  board TEXT,
  logs_key TEXT,
  logs_size INTEGER,
  logs_at INTEGER,
  checked INTEGER NOT NULL DEFAULT 0,
  sent_at INTEGER,
  created_at INTEGER NOT NULL,
  UNIQUE (version, person_id, handheld)
);
CREATE INDEX reports_person ON reports(person_id, created_at);
CREATE TABLE answers (
  report_id INTEGER NOT NULL REFERENCES reports(id),
  test_id INTEGER NOT NULL REFERENCES tests(id),
  answer TEXT NOT NULL CHECK (answer IN ('ok', 'bad', 'skip')),
  note TEXT NOT NULL DEFAULT '',
  request_id INTEGER REFERENCES requests(id),
  gap INTEGER NOT NULL DEFAULT 0,
  at INTEGER NOT NULL,
  PRIMARY KEY (report_id, test_id)
);
CREATE INDEX answers_test ON answers(test_id);

-- Bones: one row a deed. held: waits (logs, a check, a young account);
-- ok: counts; revoked: taken back. season: the final release it counted
-- toward (NULL until that release comes out).
CREATE TABLE bones (
  id INTEGER PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  amount INTEGER NOT NULL,
  kind TEXT NOT NULL,
  ref TEXT NOT NULL,
  status TEXT NOT NULL CHECK (status IN ('held', 'ok', 'revoked')),
  reason TEXT,
  season TEXT,
  created_at INTEGER NOT NULL,
  UNIQUE (person_id, kind, ref)
);
CREATE INDEX bones_person ON bones(person_id, status);
CREATE INDEX bones_season ON bones(season, status);
CREATE TABLE toys (
  person_id INTEGER NOT NULL REFERENCES people(id),
  toy TEXT NOT NULL,
  ref TEXT,
  at INTEGER NOT NULL,
  PRIMARY KEY (person_id, toy)
);

-- What Zyper says on Discord, once each
CREATE TABLE shouts (
  id INTEGER PRIMARY KEY,
  person_id INTEGER REFERENCES people(id),
  kind TEXT NOT NULL,
  ref TEXT NOT NULL,
  text TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  sent_at INTEGER,
  UNIQUE (kind, ref)
);

-- People the past release notes thank, before the Board
CREATE TABLE founding (
  name TEXT PRIMARY KEY,
  discord_id TEXT,
  releases TEXT NOT NULL,
  given_to INTEGER REFERENCES people(id)
);
CREATE INDEX founding_discord ON founding(discord_id) WHERE discord_id IS NOT NULL;

-- A test report's logs come by the same ticket
ALTER TABLE tickets ADD COLUMN report_id INTEGER REFERENCES reports(id);
-- The logs name this report's rc (the archive was read): they prove the build ran
ALTER TABLE reports ADD COLUMN logs_ok INTEGER NOT NULL DEFAULT 0;

-- Everyone already here: when their votes and bones count (src/trust.js rule)
UPDATE people SET seasoned_at = CASE
  WHEN EXISTS (SELECT 1 FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id
    WHERE i.person_id = people.id AND i.provider = 'github' AND rc.role = 'maint') THEN 0
  ELSE MIN(COALESCE(discord_created_at + 7776000000, 9000000000000000), COALESCE(github_created_at + 7776000000, 9000000000000000),
    COALESCE(discord_joined_at + 604800000, 9000000000000000),
    CASE WHEN discord_created_at IS NULL AND github_created_at IS NULL THEN created_at + 2592000000 ELSE 9000000000000000 END) END
WHERE deleted_at IS NULL;
