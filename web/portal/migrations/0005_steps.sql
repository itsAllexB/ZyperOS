-- Each event keeps the step the request was in, so the track's bars can say
-- what happened in each. Older events take the request's step of today.
ALTER TABLE events ADD COLUMN step TEXT;
UPDATE events SET step = (SELECT status FROM requests WHERE requests.id = events.request_id) WHERE step IS NULL;
