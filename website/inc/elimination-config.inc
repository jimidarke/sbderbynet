<?php

/**
 * Elimination Configuration Management
 * 
 * Handles loading, validation, and application of elimination tournament configurations
 * from JSON files. Supports hardcoded tournament formats for predictable race management.
 */

require_once('inc/data.inc');
require_once('inc/classes.inc');

// Two aggregate scores within this epsilon are the same score for tie
// purposes (advancement cuts, shared ranks).  Times are recorded at 0.001s
// resolution; half that absorbs float summation noise without ever merging
// genuinely distinct times.
define('ELIMINATION_SCORE_EPSILON', 0.0005);

/**
 * Resolve the scoring method that actually governs a round.
 *
 * The coordinator's Settings toggle (RaceInfo 'scoring': 0=average,
 * 1=drop-slowest, 2=best) OVERRIDES the config's method for multi-run
 * rounds, so one switch governs both the displayed standings and who
 * advances — previously the toggle changed display aggregates only, and
 * the tenant could race in a display-says-one-thing, advancement-does-
 * another state.  Single-run rounds (best_time QF/SF) and placement
 * finals are unaffected: the toggle has no meaning there.
 *
 * scoring=0 keeps the config's authored method (total_time for prelims;
 * order-identical to average when every racer has equal runs).
 */
function elimination_effective_scoring_method($round_config) {
    $method = $round_config['scoring_method'];
    if (($round_config['races_per_racer'] ?? 1) > 1 && $method !== 'placement') {
        $scoring = intval(read_raceinfo('scoring', 0));
        if ($scoring == 1 && $method !== 'drop_slowest') {
            error_log("Scoring setting override: round '{$round_config['round_name']}' "
                      . "{$method} -> drop_slowest (RaceInfo scoring=1)");
            return 'drop_slowest';
        }
        if ($scoring == 2 && $method !== 'best_time') {
            error_log("Scoring setting override: round '{$round_config['round_name']}' "
                      . "{$method} -> best_time (RaceInfo scoring=2)");
            return 'best_time';
        }
    }
    return $method;
}

/**
 * Load all available elimination configuration files
 * @return array Array of configuration file info
 */
function load_elimination_config_list() {
    $config_dir = 'inc/elimination-configs';
    $configs = array();
    
    if (is_dir($config_dir)) {
        $files = glob($config_dir . '/*.json');
        foreach ($files as $file) {
            $content = file_get_contents($file);
            if ($content !== false) {
                $config = json_decode($content, true);
                if ($config !== null && isset($config['format_name'])) {
                    $configs[] = array(
                        'file' => basename($file),
                        'path' => $file,
                        'name' => $config['format_name'],
                        'description' => isset($config['description']) ? $config['description'] : '',
                        'version' => isset($config['version']) ? $config['version'] : '1.0'
                    );
                }
            }
        }
    }
    
    return $configs;
}

/**
 * Load a specific elimination configuration
 * @param string $config_file Configuration file name
 * @return array|false Configuration data or false on error
 */
function load_elimination_config($config_file) {
    $config_path = 'inc/elimination-configs/' . basename($config_file);
    
    if (!file_exists($config_path)) {
        error_log("Elimination config file not found: " . $config_path);
        return false;
    }
    
    $content = file_get_contents($config_path);
    if ($content === false) {
        error_log("Failed to read elimination config file: " . $config_path);
        return false;
    }
    
    $config = json_decode($content, true);
    if ($config === null) {
        error_log("Invalid JSON in elimination config file: " . $config_path);
        return false;
    }
    
    // Validate basic structure
    if (!validate_elimination_config($config)) {
        return false;
    }
    
    return $config;
}

/**
 * Validate elimination configuration structure
 * @param array $config Configuration to validate
 * @return bool True if valid
 */
function validate_elimination_config($config) {
    // Check required top-level fields
    $required_fields = array('format_name', 'age_groups');
    foreach ($required_fields as $field) {
        if (!isset($config[$field])) {
            error_log("Missing required field in elimination config: " . $field);
            return false;
        }
    }
    
    // Validate each age group
    foreach ($config['age_groups'] as $group_key => $group) {
        if (!validate_age_group_config($group, $group_key)) {
            return false;
        }
    }
    
    return true;
}

/**
 * Validate age group configuration
 * @param array $group Age group configuration
 * @param string $group_key Age group key for error reporting
 * @return bool True if valid
 */
function validate_age_group_config($group, $group_key) {
    $required_fields = array('name', 'class_name_pattern', 'rounds');
    foreach ($required_fields as $field) {
        if (!isset($group[$field])) {
            error_log("Missing required field '{$field}' in age group '{$group_key}'");
            return false;
        }
    }
    
    // Validate rounds
    if (!is_array($group['rounds']) || empty($group['rounds'])) {
        error_log("Invalid rounds configuration for age group '{$group_key}'");
        return false;
    }
    
    foreach ($group['rounds'] as $index => $round) {
        if (!validate_round_config($round, $group_key, $index)) {
            return false;
        }
    }
    
    return true;
}

/**
 * Validate round configuration
 * @param array $round Round configuration
 * @param string $group_key Age group key for error reporting
 * @param int $round_index Round index for error reporting
 * @return bool True if valid
 */
function validate_round_config($round, $group_key, $round_index) {
    $required_fields = array('round_sequence', 'round_name', 'races_per_racer', 
                           'advancement_rule', 'scoring_method');
    foreach ($required_fields as $field) {
        if (!isset($round[$field])) {
            error_log("Missing required field '{$field}' in round {$round_index} for age group '{$group_key}'");
            return false;
        }
    }
    
    // Validate advancement rule
    $valid_advancement_rules = array('top_count', 'percentage', 'placement');
    if (!in_array($round['advancement_rule'], $valid_advancement_rules)) {
        error_log("Invalid advancement rule '{$round['advancement_rule']}' in round {$round_index} for age group '{$group_key}'");
        return false;
    }
    
    // Validate scoring method
    $valid_scoring_methods = array('total_time', 'best_time', 'average_time', 'drop_slowest', 'placement');
    if (!in_array($round['scoring_method'], $valid_scoring_methods)) {
        error_log("Invalid scoring method '{$round['scoring_method']}' in round {$round_index} for age group '{$group_key}'");
        return false;
    }
    
    return true;
}

/**
 * Find matching age group configuration for a class
 * @param array $config Elimination configuration
 * @param int $classid DerbyNet class ID
 * @return array|false Age group configuration or false if no match
 */
function find_age_group_for_class($config, $classid) {
    global $db;
    
    // Get class name from database
    $class_name = read_single_value('SELECT class FROM Classes WHERE classid = :classid', 
                                   array(':classid' => $classid));
    
    if (!$class_name) {
        error_log("Class not found for classid: " . $classid);
        return false;
    }
    
    // Try to match against age group patterns
    foreach ($config['age_groups'] as $group_key => $group) {
        if (preg_match('/' . $group['class_name_pattern'] . '/i', $class_name)) {
            return array_merge($group, array('group_key' => $group_key));
        }
    }
    
    error_log("No age group pattern matched for class: " . $class_name);
    return false;
}

/**
 * Get current elimination tournament state for a class
 * @param int $classid DerbyNet class ID
 * @return array|false Tournament state or false if no active tournament
 */
function get_elimination_tournament_state($classid) {
    global $db;
    
    $stmt = $db->prepare('SELECT * FROM EliminationTournaments WHERE classid = :classid AND active = 1');
    $stmt->execute(array(':classid' => $classid));
    $tournament = $stmt->fetch(PDO::FETCH_ASSOC);
    
    if (!$tournament) {
        return false;
    }
    
    // Load configuration
    $config = load_elimination_config($tournament['config_file']);
    if (!$config) {
        error_log("Failed to load config for tournament: " . $tournament['config_file']);
        return false;
    }
    
    // Find age group configuration
    $age_group = find_age_group_for_class($config, $classid);
    if (!$age_group) {
        return false;
    }
    
    return array(
        'tournament' => $tournament,
        'config' => $config,
        'age_group' => $age_group,
        'current_round' => $tournament['current_round'],
        'total_rounds' => count($age_group['rounds'])
    );
}

/**
 * Initialize elimination tournament for a class
 * @param int $classid DerbyNet class ID
 * @param string $config_file Configuration file to use
 * @param string $age_group_key (Optional) Explicit age group key to use
 * @return bool True on success
 */
function initialize_elimination_tournament($classid, $config_file, $age_group_key = null) {
    global $db;

    // Load and validate configuration
    $config = load_elimination_config($config_file);
    if (!$config) {
        return false;
    }

    // Find matching age group - use explicit key if provided, otherwise pattern match
    if ($age_group_key) {
        // Use explicit age group key
        if (!isset($config['age_groups'][$age_group_key])) {
            error_log("Age group key not found in config: " . $age_group_key);
            return false;
        }
        $age_group = $config['age_groups'][$age_group_key];
        $age_group['group_key'] = $age_group_key;
        error_log("Using explicit age group key: " . $age_group_key . " for class " . $classid);
    } else {
        // Fall back to pattern matching
        $age_group = find_age_group_for_class($config, $classid);
        if (!$age_group) {
            return false;
        }
        error_log("Using pattern-matched age group: " . $age_group['group_key'] . " for class " . $classid);
    }
    
    try {
        $db->beginTransaction();
        
        // Apply scheduling rules from configuration
        apply_elimination_scheduling_rules($config);
        
        // Deactivate any existing tournaments for this class
        $stmt = $db->prepare('UPDATE EliminationTournaments SET active = 0 WHERE classid = :classid');
        $stmt->execute(array(':classid' => $classid));
        
        // Create new tournament record
        $stmt = $db->prepare('INSERT INTO EliminationTournaments 
                             (classid, config_file, age_group_key, current_round, total_rounds, active, created_at)
                             VALUES (:classid, :config_file, :age_group_key, 1, :total_rounds, 1, datetime("now"))');
        $stmt->execute(array(
            ':classid' => $classid,
            ':config_file' => $config_file,
            ':age_group_key' => $age_group['group_key'],
            ':total_rounds' => count($age_group['rounds'])
        ));
        
        $tournament_id = $db->lastInsertId();
        
        // Create rounds in database - update existing Round 1 and create additional rounds
        foreach ($age_group['rounds'] as $index => $round_config) {
            if ($index === 0) {
                // Update existing Round 1 instead of creating new
                update_existing_round_for_elimination($classid, $round_config);
            } else {
                // Create new rounds for subsequent rounds
                create_elimination_round($classid, $tournament_id, $round_config);
            }
        }
        
        $db->commit();
        
        error_log("Initialized elimination tournament for class {$classid} with config {$config_file}");
        return true;
        
    } catch (Exception $e) {
        $db->rollBack();
        error_log("Failed to initialize elimination tournament: " . $e->getMessage());
        return false;
    }
}

/**
 * Apply scheduling rules from elimination configuration
 * @param array $config Elimination configuration
 */
function apply_elimination_scheduling_rules($config) {
    if (!isset($config['scheduling_rules']['heat_ordering'])) {
        return;
    }
    
    $heat_ordering = $config['scheduling_rules']['heat_ordering'];
    
    // Apply heat ordering weights from configuration
    if (isset($heat_ordering['heat_counts'])) {
        write_raceinfo('heat-counts', $heat_ordering['heat_counts']);
    }
    if (isset($heat_ordering['group_weighted_cars'])) {
        write_raceinfo('group-weighted-cars', $heat_ordering['group_weighted_cars']);
    }
    if (isset($heat_ordering['avoid_consecutive'])) {
        write_raceinfo('avoid-consecutive', $heat_ordering['avoid_consecutive']);
    }
    if (isset($heat_ordering['avoid_same_lane'])) {
        write_raceinfo('avoid-same-lane', $heat_ordering['avoid_same_lane']);
    }
    
    error_log("Applied elimination scheduling rules: avoid_consecutive=" . 
              ($heat_ordering['avoid_consecutive'] ?? 'default') . 
              ", heat_counts=" . ($heat_ordering['heat_counts'] ?? 'default') .
              ", group_weighted_cars=" . ($heat_ordering['group_weighted_cars'] ?? 'default') .
              ", avoid_same_lane=" . ($heat_ordering['avoid_same_lane'] ?? 'default'));
}

/**
 * Update existing Round 1 for elimination tournament
 * @param int $classid Class ID  
 * @param array $round_config Round configuration for first round
 */
function update_existing_round_for_elimination($classid, $round_config) {
    global $db;

    $round_sequence = $round_config['round_sequence'];  // Numeric value (1, 2, 3, etc.)
    $round_name = $round_config['round_name'];          // Display name ("1 Preliminary", etc.)

    // Update the existing Round 1 to be the first elimination round
    // IMPORTANT: round column must remain numeric for fill_in_missing_roster_entries() to work
    $stmt = $db->prepare('UPDATE Rounds
                         SET round = :round, roundname = :roundname, is_triple_elim = 1, elim_type = :elim_type
                         WHERE classid = :classid AND round = 1 AND (roundname IS NULL OR roundname = \'\')');

    $stmt->execute(array(
        ':classid' => $classid,
        ':round' => $round_sequence,  // Use numeric sequence, NOT the name
        ':roundname' => $round_name,
        ':elim_type' => $round_name   // Store round name for identification
    ));
}

/**
 * Create elimination round in database
 * @param int $classid Class ID
 * @param int $tournament_id Tournament ID
 * @param array $round_config Round configuration
 * @return int|false Round ID or false on error
 */
function create_elimination_round($classid, $tournament_id, $round_config) {
    global $db;

    $round_sequence = $round_config['round_sequence'];  // Numeric value (1, 2, 3, etc.)
    $round_name = $round_config['round_name'];          // Display name ("2 Quarter Finals", etc.)

    // Insert round using existing schema columns
    // IMPORTANT: round column must be numeric for proper ordering and roster population
    $stmt = $db->prepare('INSERT INTO Rounds (classid, round, roundname, is_triple_elim, elim_type)
                         VALUES (:classid, :round, :roundname, 1, :elim_type)');

    $stmt->execute(array(
        ':classid' => $classid,
        ':round' => $round_sequence,  // Use numeric sequence, NOT the name
        ':roundname' => $round_name,
        ':elim_type' => $round_name   // Store round name for identification
    ));

    return $db->lastInsertId();
}

/**
 * Check if a class is using elimination tournament format
 * @param int $classid Class ID
 * @return bool True if elimination tournament is active
 */
function is_elimination_tournament_active($classid) {
    global $db;
    
    $count = read_single_value('SELECT COUNT(*) FROM EliminationTournaments 
                              WHERE classid = :classid AND active = 1',
                              array(':classid' => $classid));
    return $count > 0;
}

/**
 * Get elimination tournament configuration for coordinator display
 * @param int $classid Class ID
 * @return array|false Tournament info for display or false if none
 */
function get_elimination_tournament_info($classid) {
    $state = get_elimination_tournament_state($classid);
    if (!$state) {
        return false;
    }
    
    $current_round_config = $state['age_group']['rounds'][$state['current_round'] - 1];
    
    return array(
        'tournament_id' => $state['tournament']['tournament_id'],
        'format_name' => $state['config']['format_name'],
        'age_group_name' => $state['age_group']['name'],
        'current_round' => $state['current_round'],
        'total_rounds' => $state['total_rounds'],
        'current_round_name' => $current_round_config['round_name'],
        'races_per_racer' => $current_round_config['races_per_racer'],
        'advancement_info' => format_advancement_info($current_round_config)
    );
}

/**
 * Format advancement information for display
 * @param array $round_config Round configuration
 * @return string Formatted advancement description
 */
function format_advancement_info($round_config) {
    if ($round_config['advancement_rule'] === 'placement') {
        return "Final round - determines final standings";
    } elseif ($round_config['advancement_rule'] === 'top_count') {
        return "Top {$round_config['advance_count']} advance to next round";
    } elseif ($round_config['advancement_rule'] === 'percentage') {
        return "Top {$round_config['advance_percentage']}% advance to next round";
    }
    return "Unknown advancement rule";
}

/**
 * Returns the tournament setup status for the current database.
 * Used by setup.php to render the Tournament button badge.
 *
 * @return array {
 *   state: 'unset' | 'partial' | 'complete',
 *   classes: int,        total racing groups (Classes rows)
 *   initialized: int,    classes with an active tournament row
 * }
 */
function tournament_setup_status() {
    global $db;
    $out = array('state' => 'unset', 'classes' => 0, 'initialized' => 0);
    try {
        $out['classes'] = (int)$db->query('SELECT COUNT(*) FROM Classes')->fetchColumn();
        $out['initialized'] = (int)$db->query(
            'SELECT COUNT(DISTINCT classid) FROM EliminationTournaments WHERE active = 1'
        )->fetchColumn();
    } catch (PDOException $p) {
        return $out;  // table missing or DB issue → treat as unset
    }
    if ($out['classes'] === 0 || $out['initialized'] === 0) {
        $out['state'] = 'unset';
    } else if ($out['initialized'] >= $out['classes']) {
        $out['state'] = 'complete';
    } else {
        $out['state'] = 'partial';
    }
    return $out;
}

?>