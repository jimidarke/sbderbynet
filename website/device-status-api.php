<?php
@session_start();
require_once('inc/data.inc');      // Include database connection
require_once('inc/authorize.inc'); // Include authorization

header('Content-Type: application/json');

// The race server reports device status, having logged in with the Timer role;
// race officials read it.  The 401 tells the race server to log in again.
session_write_close();
$needed_permission = $_SERVER['REQUEST_METHOD'] === 'POST'
    ? TIMER_MESSAGE_PERMISSION : (VIEW_DEVICE_STATUS | CONTROL_RACE_PERMISSION);
if (!have_permission($needed_permission)) {
    http_response_code(401); // Unauthorized
    echo json_encode(['error' => 'Unauthorized. Please log in.']);
    exit;
}

try {
    // Handle GET: Retrieve device statuses
    if ($_SERVER['REQUEST_METHOD'] === 'GET') {
        // B_*-prefixed serials are browser virtual hardware (cloud-only).
        // Hide them from the device list when not in cloud mode so a
        // mistakenly-deployed cloud image on the Pi doesn't show ghost
        // devices on the coordinator page.
        if (function_exists('is_cloud_mode') && !is_cloud_mode()) {
            $stmt = $db->query("SELECT * FROM DeviceStatus "
                             . "WHERE serial NOT LIKE 'B\\_%' ESCAPE '\\' "
                             . "ORDER BY last_updated DESC");
        } else {
            $stmt = $db->query('SELECT * FROM DeviceStatus ORDER BY last_updated DESC');
        }
        $devices = $stmt->fetchAll(PDO::FETCH_ASSOC);
        echo json_encode(['devices' => $devices]);
        exit;
    }

    // Handle POST: Insert/update device statuses
    if ($_SERVER['REQUEST_METHOD'] === 'POST') {
        $input = json_decode(file_get_contents('php://input'), true);

        if (!isset($input['devices']) || !is_array($input['devices'])) {
            http_response_code(400); // Bad Request
            echo json_encode(['error' => 'Invalid input format. Expecting a devices array.']);
            exit;
        }

        $required_fields = ['device_name', 'serial', 'uptime', 'ip_address', 'mac_address', 'wifi_signal', 'battery', 'temperature', 'memory', 'disk', 'cpu'];
        $results = [];

        foreach ($input['devices'] as $device) {
            // Validate all required fields
            foreach ($required_fields as $field) {
                if (!isset($device[$field])) {
                    $results[] = [
                        'device' => $device['serial'] ?? 'unknown',
                        'status' => 'error',
                        'message' => "Missing required field: $field"
                    ];
                    continue 2; // Skip to next device
                }
            }

            try {
                // Prepare the REPLACE statement
                $stmt = $db->prepare('REPLACE INTO DeviceStatus (
                    device_name, serial, uptime, ip_address, mac_address, wifi_signal, 
                    battery, temperature, memory, disk, cpu, last_updated, status
                ) VALUES (
                    :device_name, :serial, :uptime, :ip_address, :mac_address, :wifi_signal, 
                    :battery, :temperature, :memory, :disk, :cpu, :last_updated, :status
                )');
               
                // Execute the REPLACE query
                $success = $stmt->execute([
                    ':device_name' => $device['device_name'],
                    ':serial' => $device['serial'],
                    ':uptime' => $device['uptime'],
                    ':ip_address' => $device['ip_address'],
                    ':mac_address' => $device['mac_address'],
                    ':wifi_signal' => $device['wifi_signal'],
                    ':battery' => $device['battery'],
                    ':temperature' => $device['temperature'],
                    ':memory' => $device['memory'],
                    ':disk' => $device['disk'],
                    ':cpu' => $device['cpu'],
                    ':last_updated' => time(),
                    ':status' => $device['status'] ?? 'active',
                ]);

                $results[] = [
                    'device' => $device['serial'],
                    'status' => $success ? 'success' : 'failed'
                ];
            } catch (PDOException $e) {
                $results[] = [
                    'device' => $device['serial'],
                    'status' => 'error',
                    'message' => $e->getMessage()
                ];
            }
        }

        // Once all devices are processed, handle inactive devices and deletion in bulk.
        //
        // Cloud-mode skip: in the cloud twin no real hardware connects (only
        // browser virtual devices, which produce their own heartbeats while
        // open). Pruning silent devices would constantly delete the simulator
        // entries between race scenarios. The local Pi remains the source of
        // truth for hardware presence.
        if (!is_cloud_mode()) {
            $timestampOneMinuteAgo = time() - 60;

            // Update devices that haven't been updated in the last minute
            $stmt = $db->prepare("
                UPDATE DeviceStatus
                SET status = 'inactive'
                WHERE last_updated < :timestamp
            ");
            $stmt->execute([':timestamp' => $timestampOneMinuteAgo]);

            // Delete devices that haven't been updated in the last minute
            $stmt = $db->prepare("
                DELETE FROM DeviceStatus
                WHERE last_updated < :timestamp
            ");
            $stmt->execute([':timestamp' => $timestampOneMinuteAgo]);
        }

        // Respond with all results
        echo json_encode(['results' => $results]);
        exit;
    }

    // Unsupported request method
    http_response_code(405);
    echo json_encode(['error' => 'Invalid request method. Use GET or POST.']);

} catch (PDOException $e) {
    http_response_code(500);
    echo json_encode(['error' => 'Database error.', 'details' => $e->getMessage()]);
}
