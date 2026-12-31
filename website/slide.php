<?php
session_start();

// Serve image files out of the Images directory, according to the current images-dir setting.

require_once('inc/data.inc');
session_write_close();
require_once('inc/path-info.inc');
require_once('inc/photo-config.inc');

// path_info (URL) should be:
// slide.php/title   (no extension for title slide)
//   or
// slide.php/my-great-slide.png

// Decode each part only after splitting, so an encoded slash can't sneak in
// another path component.
$exploded = array_map('urldecode', explode('/', path_info()));
foreach (array_slice($exploded, 1) as $part) {
  if ($part === '' || $part[0] == '.' || strpbrk($part, "/\\\0") !== false) {
    // Not for probing around the file system
    http_response_code(404);
    exit(1);
  }
}

if (count($exploded) == 3 && is_acceptable_subdir($exploded[2])) {
  $exploded[1] = $exploded[1].DIRECTORY_SEPARATOR.$exploded[2];
  array_pop($exploded);
}

if (count($exploded) != 2) {
  http_response_code(404);
  exit(1);
}

$glob = $exploded[1];
// Handle title slides, including in subdirectories (e.g., "title/sponsors" or just "title")
if ($glob == 'title') {
  $glob = 'title.*';
} else if (strpos($glob, 'title/') === 0) {
  // For subdirectory case like "title/sponsors", convert to "sponsors/title.*"
  $parts = explode('/', $glob);  // URL paths always use '/' regardless of OS
  if (count($parts) == 2 && $parts[0] == 'title') {
    $glob = $parts[1] . DIRECTORY_SEPARATOR . 'title.*';
  }
}
$file_path = slide_file_path($glob);



if ($file_path !== false && is_readable($file_path) &&
    preg_match('/\.(png|jpe?g|gif|bmp|webp|svgz?|ico|tiff?)$/iD', $file_path)) {
  // Cache renewal required every 2 minutes (120 seconds), to get most of the
  // benefit of caching while allowing changing image sets in a "reasonable"
  // amount of time.
  header('Cache-Control: max-age=120, public');
  header('Expires: '.gmdate('D, d M Y H:i:s', time() + 120).' GMT');
  header('Content-type: '.pseudo_mime_content_type($file_path));
  header('X-Content-Type-Options: nosniff');
  header("Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'");

  readfile($file_path);
} else {
  http_response_code(404);
  echo "Can't read slide.";
}

?>
