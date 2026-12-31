<?php
// Uploaded files are identified by their content, never by the type or the
// extension the client claims, and are always stored with an extension from
// these lists.  That keeps an uploaded script from being stored as, say, .php.

// Returns the file name to use, or false if $tmp_path isn't a supported image.
function safe_image_name($client_name, $tmp_path) {
  $info = @getimagesize($tmp_path);
  $extensions = array(IMAGETYPE_JPEG => array('jpg', 'jpeg'),
                      IMAGETYPE_PNG => array('png'),
                      IMAGETYPE_GIF => array('gif'));
  if ($info === false || !isset($extensions[$info[2]])) {
    return false;
  }
  return safe_upload_name($client_name, $extensions[$info[2]]);
}

// Returns the file name to use, or false if $tmp_path isn't a supported video.
function safe_video_name($client_name, $tmp_path) {
  $head = (string) @file_get_contents($tmp_path, false, null, 0, 12);
  if (substr($head, 0, 4) === "\x1A\x45\xDF\xA3") {
    $extensions = array('mkv', 'webm');
  } else if (substr($head, 4, 4) === 'ftyp') {
    $extensions = array('mp4', 'm4v', 'mov');
  } else if (substr($head, 0, 4) === 'OggS') {
    $extensions = array('ogv', 'ogg');
  } else {
    return false;
  }
  return safe_upload_name($client_name, $extensions);
}

// Keeps the client's extension if it suits the content, otherwise uses the
// first of $extensions.
function safe_upload_name($client_name, $extensions) {
  $name = basename(str_replace('\\', '/', $client_name));
  $dot = strrpos($name, '.');
  $stem = $dot === false ? $name : substr($name, 0, $dot);
  $ext = $dot === false ? '' : substr($name, $dot + 1);
  if (!in_array(strtolower($ext), $extensions, true)) {
    $ext = $extensions[0];
  }
  // No dots in the stem, so there's no "photo.php.jpg", and no hidden files.
  $stem = preg_replace('/[^-a-zA-Z0-9 _]+/', '_', $stem);
  return ($stem === '' ? 'upload' : $stem).'.'.$ext;
}
?>
