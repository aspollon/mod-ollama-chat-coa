-- How each bot and creature stands with a real player (-500 hostile .. +500 close friend), and whether it knows the
-- player's name. partner: 'b<bot guid>' or 'n<creature entry>'.
CREATE TABLE IF NOT EXISTS `mod_ollama_chat_standing` (
  `player` INT UNSIGNED NOT NULL,
  `partner` VARCHAR(16) NOT NULL,
  `name` VARCHAR(64) NOT NULL DEFAULT '',
  `score` INT NOT NULL DEFAULT 0,
  `known` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `last` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`player`, `partner`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
