-- The board some handhelds need (the R36S family: R36S-V21, HL-R46H-V22...),
-- the names ZyperOS Installer's Board step lists.
ALTER TABLE requests ADD COLUMN board TEXT;
