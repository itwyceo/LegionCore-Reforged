-- Optional per-path flags for creature waypoint paths.
--
-- Bit 0 (0x01) = FOLLOW_PATH_BACKWARDS_FROM_END: after the last node the creature walks the
-- nodes back down to the first one instead of wrapping from the last node to node 0. A path
-- without the bit keeps the legacy looping behaviour.
--
-- The flags belong to the whole path, not to a single node: the bits of every row of a path are
-- merged at load, so it does not matter which node carries them.

ALTER TABLE `waypoint_data`
    ADD COLUMN `flags` INT UNSIGNED NOT NULL DEFAULT '0' AFTER `delay_chance`;

-- Carry over the flags that were kept in the optional `waypoint_path` table (PathId, Flags).
-- The table itself is left untouched, it is simply no longer read by the core.
UPDATE `waypoint_data` wd
    JOIN `waypoint_path` wp ON wp.`PathId` = wd.`id`
SET wd.`flags` = wd.`flags` | (wp.`Flags` & 0x01)
WHERE (wp.`Flags` & 0x01) <> 0;
