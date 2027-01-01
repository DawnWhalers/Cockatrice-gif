-- Servatrice db migration from version 43 to version 44

-- Drafting: cubes players save on the server, their pick history, and rooms players make.

-- cubes players save for drafting (see Command_CubeSave)
CREATE TABLE IF NOT EXISTS `cockatrice_cubes` (
  `id` int(7) unsigned NOT NULL auto_increment,
  `id_owner` int(7) unsigned NOT NULL,
  `name` varchar(60) NOT NULL,
  `descr` varchar(500) NOT NULL DEFAULT '',
  `cube_list` mediumtext NOT NULL,
  `cubecobra_id` varchar(100) NOT NULL DEFAULT '',
  `format` tinyint(2) NOT NULL DEFAULT 1,
  `shared` tinyint(1) NOT NULL DEFAULT 1,
  `card_count` int(6) NOT NULL DEFAULT 0,
  `commander_count` int(6) NOT NULL DEFAULT 0,
  `drafts` int(8) unsigned NOT NULL DEFAULT 0,
  `created` datetime NOT NULL,
  `updated` datetime NOT NULL,
  PRIMARY KEY (`id`),
  KEY `id_owner` (`id_owner`),
  FOREIGN KEY(`id_owner`) REFERENCES `cockatrice_users`(`id`) ON DELETE CASCADE ON UPDATE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 DEFAULT COLLATE utf8mb4_unicode_ci;

-- pick history of saved cubes: each card's sums over the cube's finished drafts
CREATE TABLE IF NOT EXISTS `cockatrice_cube_picks` (
  `id_cube` int(7) unsigned NOT NULL,
  `card_name` varchar(200) NOT NULL,
  `dealt` int(8) unsigned NOT NULL DEFAULT 0,
  `picked` int(8) unsigned NOT NULL DEFAULT 0,
  `pick_sum` int(10) unsigned NOT NULL DEFAULT 0,
  `first_picks` int(8) unsigned NOT NULL DEFAULT 0,
  `random_picks` int(8) unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`id_cube`, `card_name`),
  FOREIGN KEY(`id_cube`) REFERENCES `cockatrice_cubes`(`id`) ON DELETE CASCADE ON UPDATE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 DEFAULT COLLATE utf8mb4_unicode_ci;

-- rooms players made while the server ran (see Command_CreateRoom); the server
-- numbers them from 1000 so they never clash with the configured rooms
CREATE TABLE IF NOT EXISTS `cockatrice_player_rooms` (
  `id` int(7) unsigned NOT NULL auto_increment,
  `id_server` tinyint(3) NOT NULL DEFAULT 1,
  `name` varchar(50) NOT NULL,
  `descr` varchar(255) NOT NULL DEFAULT '',
  `id_creator` int(7) unsigned NULL,
  `creator_name` varchar(35) NOT NULL DEFAULT '',
  `game_types` text NOT NULL,
  `created` datetime NOT NULL,
  PRIMARY KEY (`id`),
  UNIQUE KEY `name` (`id_server`, `name`),
  FOREIGN KEY(`id_creator`) REFERENCES `cockatrice_users`(`id`) ON DELETE SET NULL ON UPDATE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 DEFAULT COLLATE utf8mb4_unicode_ci;

UPDATE cockatrice_schema_version SET version=44 WHERE version=43;
