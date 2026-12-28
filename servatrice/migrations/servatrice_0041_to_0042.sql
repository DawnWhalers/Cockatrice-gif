-- Servatrice db migration from version 41 to version 42

-- Display names: the name other players see, separate from the login name.
-- NULL means "show the login name", so existing accounts look the same as before.
-- The unique key uses the table's case-insensitive collation, and NULLs never clash.

ALTER TABLE `cockatrice_users`
  ADD COLUMN `displayname` varchar(64) DEFAULT NULL AFTER `card_art_params`,
  ADD UNIQUE KEY `displayname` (`displayname`);

UPDATE cockatrice_schema_version SET version=42 WHERE version=41;
