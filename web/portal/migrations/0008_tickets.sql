-- Logs a handheld's Report a Bug sends with no sign-in: a one-time ticket the
-- QR code carries. The report sent with it takes the logs within the hour;
-- the daily clean-up removes the rest. ip_hash: the sender's address, hashed,
-- only to count a few an hour.
CREATE TABLE tickets (
  id TEXT PRIMARY KEY,
  key TEXT NOT NULL,
  size INTEGER NOT NULL,
  ip_hash TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  request_id INTEGER REFERENCES requests(id)
);
CREATE INDEX tickets_ip ON tickets(ip_hash, created_at);
CREATE INDEX tickets_open ON tickets(created_at) WHERE request_id IS NULL;
