-- mod-ollama-chat-coa: the world's memory of real players (deeds, conversations), for prompts and rumours.
CREATE TABLE IF NOT EXISTS `ollama_chat_memory` (
  `id` INT UNSIGNED NOT NULL,
  `subject` INT UNSIGNED NOT NULL COMMENT 'the player it is about',
  `partner` VARCHAR(24) NOT NULL DEFAULT '' COMMENT 'n<creature entry>, b<bot guid> or empty',
  `map` SMALLINT UNSIGNED NOT NULL DEFAULT 0,
  `zone` INT UNSIGNED NOT NULL DEFAULT 0,
  `area` INT UNSIGNED NOT NULL DEFAULT 0,
  `x` FLOAT NOT NULL DEFAULT 0,
  `y` FLOAT NOT NULL DEFAULT 0,
  `importance` TINYINT UNSIGNED NOT NULL DEFAULT 1,
  `at` INT UNSIGNED NOT NULL DEFAULT 0,
  `text` VARCHAR(400) NOT NULL DEFAULT '',
  PRIMARY KEY (`id`),
  KEY `subject` (`subject`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
