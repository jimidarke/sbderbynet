// Pull-Forward dedicated page logic.
//
// Backed by globals from pull-forward.php:
//   g_pf_roundid           - integer roundid of the running round
//   g_pf_has_active_round  - boolean
//   g_pf_roster            - [{racerid, firstname, lastname, carnumber, carname, unraced_heats}]
//   g_pf_round_label       - display string for the running round
//
// AJAX endpoint: action.php?action=schedule.pullforward
//   Dry-run returns the proposal that an immediate execute would apply
//   (the algorithm is deterministic against current chart state).

var g_pf_selected_racerid = null;

$(function () {
  if (!g_pf_has_active_round || !Array.isArray(g_pf_roster) || g_pf_roster.length === 0) {
    return;
  }
  renderRoster();
});

function renderRoster() {
  var $roster = $('#pf-roster').empty();
  for (var i = 0; i < g_pf_roster.length; i++) {
    var r = g_pf_roster[i];
    var name = (r.firstname || '') + ' ' + (r.lastname || '');
    var $row = $('<div>')
      .addClass('pf-racer-row')
      .attr('data-racerid', r.racerid)
      .attr('role', 'button')
      .attr('tabindex', '0');
    $row.append($('<span>').addClass('pf-car').text('#' + pinnyDisplay(r.carnumber)));
    $row.append($('<span>').addClass('pf-name').text(name.trim() || '(no name)'));
    $row.append($('<span>').addClass('pf-badge')
      .text(r.unraced_heats + ' heat' + (r.unraced_heats === 1 ? '' : 's')));
    $row.on('click keydown', function (ev) {
      if (ev.type === 'keydown' && ev.which !== 13 && ev.which !== 32) return;
      ev.preventDefault();
      var rid = parseInt($(this).attr('data-racerid'), 10);
      pfSelectRacer(rid);
    });
    $roster.append($row);
  }
}

function pfSelectRacer(racerid) {
  g_pf_selected_racerid = racerid;
  $('#pf-roster .pf-racer-row').removeClass('pf-selected');
  $('#pf-roster .pf-racer-row[data-racerid="' + racerid + '"]').addClass('pf-selected');
  $('#pf-error').addClass('hidden').empty();
  $('#pf-preview').removeClass('hidden').html('<p class="pf-loading">Simulating…</p>');
  $('#pf-actions').addClass('hidden');

  $.ajax('action.php', {
    type: 'POST',
    data: {
      action: 'schedule.pullforward',
      roundid: g_pf_roundid,
      dropout_racerid: racerid,
      'dry-run': 1
    },
    success: function (data) {
      if (data && data.outcome && data.outcome.code === 'success' && data.proposal) {
        renderProposal(data.proposal);
        $('#pf-actions').removeClass('hidden');
        scrollIntoView('#pf-preview');
      } else {
        var code = data && data.outcome ? data.outcome.code : 'unknown';
        var msg  = data && data.outcome ? data.outcome.description : 'Unknown error';
        if (code === 'no_gaps') {
          $('#pf-preview').html(
            '<div class="pf-info"><strong>No remaining heats</strong>' +
            ' — this racer has already finished the round.</div>');
        } else {
          $('#pf-preview').html(
            '<div class="pf-error-inline">Could not generate preview: ' +
            $('<div>').text(msg).html() + '</div>');
        }
        $('#pf-actions').addClass('hidden');
      }
    },
    error: function () {
      $('#pf-preview').html(
        '<div class="pf-error-inline">Server error generating preview. ' +
        'Try again, or fall back to plain dropout from the coordinator page.</div>');
      $('#pf-actions').addClass('hidden');
    }
  });
}

// "#0435" for a racer; "#0435 Justin Lee" when the name is wanted too.
function pfPinny(carnumber) {
  return '#' + pinnyDisplay(carnumber);
}
function pfWho(entry) {
  return pfPinny(entry.carnumber) + (entry.racer_name ? ' ' + entry.racer_name : '');
}

// "Lane 2", "Lane 2 and Lane 3", "Lane 1, Lane 2 and Lane 3"
function pfJoin(items) {
  if (items.length <= 1) return items.join('');
  return items.slice(0, -1).join(', ') + ' and ' + items[items.length - 1];
}

// The Apply screen.  It is built around lanes, because that is how the
// staging area is laid out: carts queue in lane rows and can only roll
// straight ahead, so a withdrawal is closed by that lane rolling forward.
// What the coordinator needs from this screen, in order:
//   1. what to tell staging (one line per lane),
//   2. anything that needs a second look (a kid who has only just raced, a
//      change to the heat at the start line),
//   3. who is in the next few heats now,
//   4. where the empty lanes end up.
function renderProposal(proposal) {
  var $p = $('#pf-preview').empty();
  var moves = proposal.moves || [];
  var lanes = proposal.lanes || [];
  var byes = proposal.trailing_byes || [];
  var warnings = proposal.warnings || [];
  var blocked = proposal.blocked || [];
  var removed = proposal.removed_heats || [];
  var upcoming = proposal.upcoming || [];
  var runsLeft = proposal.dropout.gaps_created;

  var dropoutLine = $('<div>').addClass('pf-dropout-line');
  dropoutLine.append($('<span>').addClass('pf-dropout-label').text('Withdrawing: '));
  dropoutLine.append($('<strong>').text(proposal.dropout.name + ' (' + pfPinny(proposal.dropout.carnumber) + ')'));
  dropoutLine.append($('<span>').addClass('pf-dropout-gaps')
    .text(' — ' + runsLeft + ' run' + (runsLeft === 1 ? '' : 's') + ' left'));
  $p.append(dropoutLine);

  $p.append(pfLanesSection(lanes, moves, byes));

  var $headsUp = pfHeadsUpSection(proposal, moves, byes, warnings, blocked);
  if ($headsUp) $p.append($headsUp);

  var $upcoming = pfUpcomingSection(upcoming, proposal.current_heat);
  if ($upcoming) $p.append($upcoming);

  var $empties = pfEmptyLanesSection(byes, removed);
  if ($empties) $p.append($empties);

  if (moves.length > 0) {
    $p.append(pfAllChangesSection(moves));
  }

  if (proposal.announcement) {
    $p.append($('<div>').addClass('pf-section pf-announcement')
      .append($('<h3>').text('Apply + Announce shows this on every kiosk'))
      .append($('<p>').addClass('pf-announcement-text').text(proposal.announcement)));
  }

  var note = 'Applying also un-checks inspection for ' + pfPinny(proposal.dropout.carnumber) +
             ' so they cannot be re-scheduled by mistake.';
  if (proposal.undo_until_heat) {
    note += ' Undo works until Heat ' + proposal.undo_until_heat +
            ' is raced (Undo Pull Forward, on the coordinator page).';
  }
  $p.append($('<div>').addClass('pf-side-effect-note').text(note));
}

// TELL STAGING: one row per lane.
function pfLanesSection(lanes, moves, byes) {
  var $section = $('<div>').addClass('pf-section pf-lanes')
    .append($('<h3>').text('Tell staging'));

  if (moves.length === 0) {
    // No empty lanes either means the heats the kid was in are simply gone.
    $section.append($('<p>').addClass('pf-empty').text(byes.length > 0
      ? 'No racers available to pull forward — all gaps will become empty lanes.'
      : 'No carts need to move.'));
    return $section;
  }

  for (var i = 0; i < lanes.length; i++) {
    var lane = lanes[i];
    var $row = $('<div>').addClass('pf-lane-row');
    $row.append($('<span>').addClass('pf-lane-name').text('Lane ' + lane.lane));
    var $what = $('<span>').addClass('pf-lane-what');
    if (!lane.changed) {
      $what.append($('<span>').addClass('pf-lane-main').text('no change'));
    } else {
      $row.addClass('pf-lane-changed');
      var oneSpot = (lane.shift_max === 1);
      $what.append($('<span>').addClass('pf-lane-main')
        .text('rolls forward ' + (oneSpot ? 'one spot ' : '') + 'from Heat ' + lane.from_heat));
      var carts = lane.carts + (lane.carts === 1 ? ' cart races ' : ' carts race ') +
                  (oneSpot ? 'one heat sooner' : 'sooner (up to ' + lane.shift_max + ' heats)');
      $what.append($('<span>').addClass('pf-lane-detail')
        .text(pfPinny(lane.next_up.carnumber) + ' is now in Heat ' + lane.next_up.to_heat +
              ' · ' + carts));
    }
    $row.append($what);
    $section.append($row);
  }
  $section.append($('<p>').addClass('pf-lanes-rule').text('Nobody changes lanes.'));
  return $section;
}

// HEADS UP: only shown when there is something to flag.
function pfHeadsUpSection(proposal, moves, byes, warnings, blocked) {
  var $ul = $('<ul>');
  var i;

  if (proposal.stops_racing) {
    // Everyone left in the heat at the start line has withdrawn.
    $ul.append($('<li>').addClass('pf-headsup-now')
      .text('Heat ' + proposal.current_heat + ' is at the start line now and nobody is left in it. ' +
            'It is removed and racing stops — choose what races next on the coordinator page.'));
  } else if (proposal.touches_current_heat && proposal.current_heat) {
    var now = [];
    for (i = 0; i < moves.length; i++) {
      if (moves[i].gap_heat === proposal.current_heat) {
        now.push(pfPinny(moves[i].carnumber) + ' rolls up into Lane ' + moves[i].gap_lane);
      }
    }
    for (i = 0; i < byes.length; i++) {
      if (byes[i].heat === proposal.current_heat) {
        now.push('Lane ' + byes[i].lane + ' runs empty');
      }
    }
    $ul.append($('<li>').addClass('pf-headsup-now')
      .text('Heat ' + proposal.current_heat + ' is at the start line now: ' + pfJoin(now) + '.'));
  }

  for (i = 0; i < warnings.length; i++) {
    var w = warnings[i];
    // Older responses only carry the pair of heats, in order.
    var placed = w.placed_heat || w.heats[1];
    var other = w.other_heat || w.heats[0];
    var gap = w.gap || Math.abs(placed - other);
    var apart = (gap <= 1) ? 'straight' : gap + ' heats';
    $ul.append($('<li>').addClass('pf-headsup-warn')
      .text(pfWho(w) + ' is now in Heat ' + placed + ', ' + apart +
            (other < placed ? ' after' : ' before') + ' their Heat ' + other +
            ' run — may not be back up the hill in time.'));
  }

  for (i = 0; i < blocked.length; i++) {
    var b = blocked[i];
    $ul.append($('<li>').addClass('pf-headsup-blocked')
      .text('Lane ' + b.lane + ' stays empty in Heat ' + b.heat + ' — the cart behind (' +
            pfWho(b) + ') is already in that heat.'));
  }

  if ($ul.children().length === 0) return null;
  return $('<div>').addClass('pf-section pf-headsup')
    .append($('<h3>').text('Heads up'))
    .append($ul);
}

// NEXT HEATS: the line-up the staging area should now have.
function pfUpcomingSection(upcoming, currentHeat) {
  if (upcoming.length === 0) return null;

  var $section = $('<div>').addClass('pf-section pf-upcoming')
    .append($('<h3>').text('Next heats after this change'));

  var anyChange = false;
  var h, c;
  for (h = 0; h < upcoming.length; h++) {
    for (c = 0; c < upcoming[h].lanes.length; c++) {
      if (upcoming[h].lanes[c].changed) anyChange = true;
    }
  }

  if (!anyChange) {
    var first = upcoming[0].heat;
    var last = upcoming[upcoming.length - 1].heat;
    $section.append($('<p>').addClass('pf-upcoming-nochange')
      .text('No change to Heat' + (first === last ? ' ' + first : 's ' + first + '-' + last) +
            ' — nothing for staging to do right now.'));
    return $section;
  }

  var $table = $('<table>').addClass('pf-upcoming-table');
  var $head = $('<tr>').append($('<th>').text('Heat'));
  for (c = 0; c < upcoming[0].lanes.length; c++) {
    $head.append($('<th>').text('Lane ' + upcoming[0].lanes[c].lane));
  }
  $table.append($('<thead>').append($head));

  var $tbody = $('<tbody>');
  for (h = 0; h < upcoming.length; h++) {
    var heat = upcoming[h];
    var $tr = $('<tr>');
    var $heatCell = $('<td>').addClass('pf-upcoming-heat').text(heat.heat);
    if (heat.heat === currentHeat) {
      $tr.addClass('pf-upcoming-current');
      $heatCell.append($('<span>').addClass('pf-upcoming-now').text('at the line'));
    }
    $tr.append($heatCell);
    for (c = 0; c < heat.lanes.length; c++) {
      var cell = heat.lanes[c];
      var $td = $('<td>');
      if (cell.changed) $td.addClass('pf-cell-changed');
      if (cell.racerid === null || cell.racerid === undefined) {
        $td.addClass('pf-cell-empty').text(cell.changed ? 'empty' : '—');
      } else {
        $td.append($('<span>').addClass('pf-cell-pinny').text(pfPinny(cell.carnumber)));
        if (cell.changed && cell.was_heat) {
          $td.append($('<span>').addClass('pf-cell-was').text('was Heat ' + cell.was_heat));
        }
      }
      $tr.append($td);
    }
    $tbody.append($tr);
  }
  $table.append($tbody);
  $section.append($table);
  return $section;
}

// EMPTY LANES: where the gaps end up, or the heat that disappears.
function pfEmptyLanesSection(byes, removed) {
  if (byes.length === 0 && removed.length === 0) return null;

  var $section = $('<div>').addClass('pf-section pf-byes')
    .append($('<h3>').text('Empty lanes after this change'));
  var i;

  if (removed.length > 0) {
    var names = [];
    for (i = 0; i < removed.length; i++) names.push(removed[i]);
    var lastHeat = Math.min.apply(null, removed) - 1;
    $section.append($('<p>').text(
      (removed.length === 1 ? 'Heat ' + names[0] + ' is removed'
                            : 'Heats ' + pfJoin(names) + ' are removed') +
      ' — nobody is left in ' + (removed.length === 1 ? 'it' : 'them') +
      '. The round now ends at Heat ' + lastHeat + '.'));
  }

  // Group the empty slots by heat: "Heat 73 runs with Lane 2 and Lane 3 empty."
  var byHeat = {};
  var order = [];
  for (i = 0; i < byes.length; i++) {
    if (!byHeat[byes[i].heat]) {
      byHeat[byes[i].heat] = [];
      order.push(byes[i].heat);
    }
    byHeat[byes[i].heat].push('Lane ' + byes[i].lane);
  }
  for (i = 0; i < order.length; i++) {
    $section.append($('<p>').text(
      'Heat ' + order[i] + ' runs with ' + pfJoin(byHeat[order[i]]) + ' empty.'));
  }
  return $section;
}

// EVERY CHANGE: the full kid-by-kid list, folded away by default.
function pfAllChangesSection(moves) {
  var $table = $('<table>').addClass('pf-moves-table');
  $table.append('<thead><tr>' +
    '<th>Now in</th><th>Lane</th><th>Racer</th><th>Was in</th>' +
    '</tr></thead>');
  var $tbody = $('<tbody>');
  for (var i = 0; i < moves.length; i++) {
    var m = moves[i];
    var $tr = $('<tr>');
    $tr.append($('<td>').text('Heat ' + m.gap_heat));
    $tr.append($('<td>').text('Lane ' + m.gap_lane));
    $tr.append($('<td>').text(m.racer_name + ' (' + pfPinny(m.carnumber) + ')'));
    $tr.append($('<td>').text('Heat ' + m.source_heat));
    $tbody.append($tr);
  }
  $table.append($tbody);

  return $('<details>').addClass('pf-section pf-all-changes')
    .append($('<summary>').text('Every change (' + moves.length + ')'))
    .append($table);
}

function pfApply(sendBroadcast) {
  if (!g_pf_selected_racerid) return;

  $('.pf-btn').prop('disabled', true);
  $('#pf-error').addClass('hidden').empty();

  $.ajax('action.php', {
    type: 'POST',
    data: {
      action: 'schedule.pullforward',
      roundid: g_pf_roundid,
      dropout_racerid: g_pf_selected_racerid,
      'dry-run': 0,
      send_broadcast: sendBroadcast ? 1 : 0
    },
    success: function (data) {
      if (data && data.outcome && data.outcome.code === 'success') {
        window.location = 'coordinator.php?pf_committed=1';
      } else {
        var msg = data && data.outcome ? data.outcome.description : 'Unknown error';
        showApplyError('Apply failed: ' + msg);
      }
    },
    error: function () {
      showApplyError('Server error during apply. Schedule was NOT changed. ' +
                     'Re-select the racer and try again.');
    }
  });
}

function showApplyError(msg) {
  $('.pf-btn').prop('disabled', false);
  $('#pf-error').removeClass('hidden').text(msg);
  scrollIntoView('#pf-error');
}

function pfDiscard() {
  window.location = 'coordinator.php';
}

function scrollIntoView(sel) {
  var el = $(sel).get(0);
  if (el && typeof el.scrollIntoView === 'function') {
    el.scrollIntoView({behavior: 'smooth', block: 'start'});
  }
}
