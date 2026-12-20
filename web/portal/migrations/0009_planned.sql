-- The version a maintainer plans a request for ("1.1.3"), shown to everyone
ALTER TABLE requests ADD COLUMN planned_for TEXT;
CREATE INDEX requests_planned ON requests(planned_for) WHERE planned_for IS NOT NULL;
