-- The ZyperOS Board. Times are milliseconds since 1970 (Date.now()).

CREATE TABLE people (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  email TEXT,
  created_at INTEGER NOT NULL,
  deleted_at INTEGER,
  blocked INTEGER NOT NULL DEFAULT 0,
  notify INTEGER NOT NULL DEFAULT 1,
  discord_created_at INTEGER
);
CREATE UNIQUE INDEX people_email ON people(email) WHERE email IS NOT NULL;

CREATE TABLE identities (
  provider TEXT NOT NULL CHECK (provider IN ('discord', 'github', 'email')),
  provider_id TEXT NOT NULL,
  person_id INTEGER NOT NULL REFERENCES people(id),
  login TEXT,
  PRIMARY KEY (provider, provider_id)
);
CREATE INDEX identities_person ON identities(person_id);

CREATE TABLE sessions (
  token_hash TEXT PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  expires_at INTEGER NOT NULL
);

CREATE TABLE login_links (
  token_hash TEXT PRIMARY KEY,
  code_hash TEXT NOT NULL,
  nonce_hash TEXT,
  email TEXT NOT NULL,
  expires_at INTEGER NOT NULL,
  used_at INTEGER,
  code_used_at INTEGER,
  attempts INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);
CREATE INDEX login_links_email ON login_links(email, created_at);

CREATE TABLE requests (
  id INTEGER PRIMARY KEY,
  kind TEXT NOT NULL CHECK (kind IN ('bug', 'idea')),
  title TEXT NOT NULL,
  body TEXT NOT NULL DEFAULT '',
  status TEXT NOT NULL DEFAULT 'new' CHECK (status IN ('new', 'accepted', 'progress', 'ready', 'released', 'closed', 'merged', 'hidden', 'draft')),
  area TEXT NOT NULL DEFAULT 'firmware' CHECK (area IN ('firmware', 'site', 'discord')),
  handheld TEXT,
  found_on TEXT,
  person_id INTEGER REFERENCES people(id),
  origin_provider TEXT,
  origin_id TEXT,
  origin_name TEXT,
  origin_url TEXT,
  needs_design INTEGER NOT NULL DEFAULT 0,
  merged_into INTEGER REFERENCES requests(id),
  close_reason TEXT,
  ready_in TEXT,
  released_in TEXT,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE INDEX requests_status ON requests(status);
CREATE INDEX requests_person ON requests(person_id, created_at);
CREATE UNIQUE INDEX requests_origin ON requests(origin_url) WHERE origin_url IS NOT NULL;

CREATE TABLE votes (
  request_id INTEGER NOT NULL REFERENCES requests(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  PRIMARY KEY (request_id, person_id)
);
CREATE INDEX votes_person ON votes(person_id);

CREATE TABLE follows (
  request_id INTEGER NOT NULL REFERENCES requests(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  PRIMARY KEY (request_id, person_id)
);
CREATE INDEX follows_person ON follows(person_id);

CREATE TABLE works (
  request_id INTEGER NOT NULL REFERENCES requests(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  PRIMARY KEY (request_id, person_id)
);

CREATE TABLE comments (
  id INTEGER PRIMARY KEY,
  request_id INTEGER NOT NULL REFERENCES requests(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  body TEXT NOT NULL,
  is_dev INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);
CREATE INDEX comments_request ON comments(request_id, created_at);
CREATE INDEX comments_person ON comments(person_id, created_at);

CREATE TABLE media (
  key TEXT PRIMARY KEY,
  request_id INTEGER NOT NULL REFERENCES requests(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  type TEXT NOT NULL,
  size INTEGER NOT NULL,
  slot INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  UNIQUE (request_id, slot)
);

CREATE TABLE done_items (
  id INTEGER PRIMARY KEY,
  request_id INTEGER NOT NULL REFERENCES requests(id),
  text TEXT NOT NULL,
  ok INTEGER NOT NULL DEFAULT 0,
  pos INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX done_items_request ON done_items(request_id, pos);

CREATE TABLE claims (
  request_id INTEGER PRIMARY KEY REFERENCES requests(id),
  approved INTEGER NOT NULL DEFAULT 1,
  last_activity INTEGER NOT NULL,
  warned INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);
CREATE TABLE claim_people (
  request_id INTEGER NOT NULL REFERENCES requests(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  PRIMARY KEY (request_id, person_id)
);

CREATE TABLE prs (
  number INTEGER NOT NULL,
  request_id INTEGER NOT NULL REFERENCES requests(id),
  rel TEXT NOT NULL CHECK (rel IN ('fixes', 'part')),
  state TEXT NOT NULL CHECK (state IN ('open', 'draft', 'merged', 'closed')),
  merge_sha TEXT,
  merged_at INTEGER,
  PRIMARY KEY (number, request_id)
);
CREATE INDEX prs_request ON prs(request_id);

CREATE TABLE events (
  id INTEGER PRIMARY KEY,
  request_id INTEGER NOT NULL REFERENCES requests(id),
  text TEXT NOT NULL,
  person_id INTEGER,
  created_at INTEGER NOT NULL
);
CREATE INDEX events_request ON events(request_id, created_at);

CREATE TABLE updates (
  id INTEGER PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  request_id INTEGER REFERENCES requests(id),
  text TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  seen INTEGER NOT NULL DEFAULT 0,
  sent INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX updates_person ON updates(person_id, seen);

CREATE TABLE webhook_deliveries (
  id TEXT PRIMARY KEY,
  received_at INTEGER NOT NULL
);

CREATE TABLE role_cache (
  github_id TEXT PRIMARY KEY,
  role TEXT NOT NULL,
  checked_at INTEGER NOT NULL
);

CREATE TABLE settings (
  key TEXT PRIMARY KEY,
  value TEXT NOT NULL
);
