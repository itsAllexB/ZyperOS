-- How a tool's draft was approved: in the signed-in browser, or through the
-- MCP by a maintainer whose tool has "Approve without the browser" on
ALTER TABLE mcp_drafts ADD COLUMN approved_via TEXT CHECK (approved_via IN ('browser', 'mcp'));
ALTER TABLE mcp_drafts ADD COLUMN approved_at INTEGER;
