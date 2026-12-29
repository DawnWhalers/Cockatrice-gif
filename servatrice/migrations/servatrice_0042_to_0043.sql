-- Servatrice db migration from version 42 to version 43

-- AI agents: accounts the server's admin marks as run by an AI. Only an admin can set
-- these, by SQL or (on Railway) the AI_AGENT_ACCOUNTS variable; no client command changes them.
-- The server shows a marked account's display name as "[AI] " followed by the name it picked.
-- ai_operator is who runs the agent, for the client's tooltip ("AI agent run by ...").

ALTER TABLE `cockatrice_users`
  ADD COLUMN `ai_agent` tinyint(1) NOT NULL DEFAULT 0 AFTER `displayname`,
  ADD COLUMN `ai_operator` varchar(64) DEFAULT NULL AFTER `ai_agent`;

UPDATE cockatrice_schema_version SET version=43 WHERE version=42;
