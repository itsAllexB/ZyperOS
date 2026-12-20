-- Counts for simple limits (src/limits.js): a key a window, gone after it
CREATE TABLE hits (
  k TEXT PRIMARY KEY,
  n INTEGER NOT NULL,
  until INTEGER NOT NULL
);
