// Requires dashboard-ajax.js

// Data structure describing each round:  
// 
// round = { roundid: 
//           class: 
//           name:
//           round: (number)
//           roster_size, passed, unscheduled
//           heats_scheduled, heats_run
//           category: one of ("now-racing", "master-schedule",
//                             "ready-to-race", "not-yet-scheduled",
//                             "done-racing",)
//         }
// (racers_scheduled = passed - unscheduled)
// (master-schedule is applied to a synthesized 'totals' round.)
// (now-racing category is applied to the currently-running round.)
//
// A layout sorts the roundids into bins that determine the order in which they
// should be shown.
//
// layout = {'now-racing': []
//           'ready-to-race': [],
//           'not-yet-scheduled': []
//           'done-racing': [],
//          };
//
// g_rounds_layout records the last layout used, to determine whether the page
// really needs updating.

// Page structure is:
//
// div.double_control_column
//   div.scheduling_control_group      #now-racing-group
// div.control_column_container
//   div.control_column
//     div.control_group.heat_control_group
//       (Controls for racing, including #is-current-racing flipswitch.)
//     div.control_group               #supplemental-control-group
//       div                           #add-new-rounds-button
//       div                           #now-racing-group-buttons
//     div.control_group.timer_control_group
//       #timer_status_icon, other stuff
//     div.control_group.queue_control_group
//     div.control_group.replay_control_group
//       #replay_status_icon, replay controls
//   div.control_column
//     div.master_schedule_group       #master-schedule-group
//     div.scheduling_control_group    #ready-to-race-group
//     div.scheduling_control_group    #not-yet-scheduled-group
//     div.scheduling_control_group    #done-racing-group

// g_current_heat_racers remembers who the racers in the current heat
// are, so the modal for manual heat results can be populated when
// displayed.
g_current_heat_racers = new Array();

// The "current" heat as shown to the user.  The timer may cause the server's
// idea of the "current" heat to advance, but, like the now-racing page, we hold
// our "current" heat a few seconds beyond the reporting of results.
g_current_heat = { roundid: 0, heat: 0, hold_until: Date.now() - 1 };

// To avoid rewriting (as opposed to updating) round controls constantly,
// keep this signature that gives the roundids in each category, in order.
// We only need to rewrite the round controls when this signature changes.
g_rounds_layout = {
  "now-racing": ["force a first run"],
  "ready-to-race": [],
  "not-yet-scheduled": [],
  "done-racing": [],
};

// Processing a response from coordinator_poll can force the isracing
// flipswitch to change state.  We don't want that change to trigger
// an ajax request to update the database: if we get a little bit out
// of sync with the database, it'll put us into a feedback cycle that
// never ends.
//
// Use this boolean to mark changes induced programmatically, as
// opposed to user input.
g_updating_current_round = false;

// If any of the "new round" modals is open, we don't want to be
// rewriting all the controls.  This boolean tells whether we have the
// modal open.
g_new_round_modal_open = false;

// Each time a polling result arrives, we update this array describing the
// rounds that have completed.  If the user clicks on the "Add New Round"
// button, this array is used to populate both the choose_new_round_modal and
// the new_round_modal dialogs.
// Each entry is:
//    {classid, class, round, roundid, name, aggregate, category, subgroups,
//     heats_run,heats_scheduled,passed,racers_scheduled,racers_unscheduled,roster_size}
g_completed_rounds = [];

// Roundids of an aggregate rounds
g_aggregate_rounds = [];

// Pull-forward undo state (set from poll data)
var g_pull_forward_undo = null;

function find_by_classid(classes, classid) {
  for (var i = 0; i < classes.length; ++i) {
    if (classes[i].classid == classid) {
      return classes[i];
    }
  }
}

function update_for_last_heat(json) {
  var rerun_type = json["last-heat"];
  var button = $("#rerun-button");
  var enable = true;
  button.attr("data-rerun", rerun_type);
  if (rerun_type == "recoverable") {
    button.val("Reinstate Heat");
  } else {
    var results = false;
    for (var i = 0; i < json.racers.length; ++i) {
      if (json.racers[i]["finishtime"] || json.racers[i]["finishplace"] > 0) {
        results = true;
      }
    }
    if (results) {
      button.val("Re-Run This Heat");
      button.attr("data-rerun", "current");
    } else if (rerun_type == "none") {
      button.val("Re-Run");
      enable = false;
    } /* rerun_type == 'available' */ else {
      button.val("Re-Run Previous");
    }
  }
  button.prop("disabled", !enable);
}

// Generate page contents in response to poll.coordinator output

function update_for_current_round(current) {
  var isracing_checkbox = $("#is-currently-racing");
  if (isracing_checkbox.prop("checked") != current["now_racing"]) {
    isracing_checkbox.prop("checked", current["now_racing"]);
    g_updating_current_round = true;
    try {
      isracing_checkbox.trigger("change", true);
    } finally {
      g_updating_current_round = false;
    }
  }
}

function generate_timer_state_group(tstate) {
  // console.log(tstate);

  $("#timer_status_text").text(tstate.message);
  $("#timer_status_icon").attr("src", tstate.icon);
  if (tstate.lanes != "" && tstate.lanes > 0) {
    $("#lane_count").text(tstate.lanes);
  }
}

// Function to generate the status table dynamically
// function generate_timer_capture_status_table(tstate) {
//   console.log(tstate); // Debugging output

//   let tbody = document.getElementById("timer-statuses");
//   tbody.innerHTML = ""; // Clear existing rows before adding new ones

//   tstate.forEach((timer) => {
//     let row = document.createElement("tr");

//     let labelCell = document.createElement("td");
//     labelCell.className = "timer-label";
//     labelCell.textContent = timer.label;

//     let onlineCell = document.createElement("td");
//     onlineCell.className = timer.online ? "timer-online" : "timer-offline";
//     onlineCell.textContent = timer.online ? "Online" : "OFFLINE";

//     let readyCell = document.createElement("td");
//     readyCell.className = timer.ready ? "timer-ready" : "timer-not-ready";
//     readyCell.textContent = timer.ready ? "Ready" : "NOT READY";

//     row.appendChild(labelCell);
//     row.appendChild(onlineCell);
//     row.appendChild(readyCell);

//     tbody.appendChild(row);
//   });
// }

function generate_replay_state_group(replay_state) {
  $("#replay_status").text(replay_state.message);
  $("#replay_status_icon").attr("src", replay_state.icon);
  $("#test_replay").toggleClass("hidden", !replay_state.connected);
}

// Updates progress bars with new progress values
function inject_progress_bars(control_group, round) {
  if (round.roster_size > 0) {
    // bar2 (yellow) = passed
    // bar1 (blue) = scheduled
    // Trouble here will be scheduled-but-no-longer-passed, i.e., scheduled > passed
    var passed = round.passed;
    control_group
      .find(".racers .bar2")
      .width((100 * passed) / round.roster_size + "%");
    if (passed > 0) {
      control_group
        .find(".racers .bar1")
        .width((100 * (round.passed - round.unscheduled)) / passed + "%");
    }
  }

  if (round.heats_scheduled > 0) {
    control_group
      .find(".heats .bar1")
      .width((100 * round.heats_run) / round.heats_scheduled + "%");
  }
}

// Injects new progress values into the progress text
function inject_progress_text(control_group, round) {
  control_group.find("[data-name=roster_size]").text(round.roster_size);
  control_group.find("[data-name=n_passed]").text(round.passed);
  control_group.find("[data-name=n_registered]").text(round.registered);
  control_group
    .find("[data-name=scheduled]")
    .text(round.passed - round.unscheduled);
  control_group
    .find("[data-name=n_heats_scheduled]")
    .text(round.heats_scheduled);
  control_group.find("[data-name=n_heats_run]").text(round.heats_run);
}

// Constructs a control group div for this round:
//   div.heat-lineup, only for the current heat
//   div.roundno
//   h3
//   (progress text), collapsible
//   (progress bars)
//   div.collapsible[data-name='buttons']
//
// round = { roundid:
//           class:
//           round: (number)
//           roster_size, passed, racers_scheduled, heats_scheduled, heats_run
//           category: ("master-schedule", "ready-to-race", "not-yet-scheduled", "done-racing")
//         }
// current = { roundid: }
// timer_state = { lanes: }
//

//  div.control_group data-roundid=
//    h3.roundclass
//      img(triangle)
//    div.collapsible
//      p (racers, heats)
//    div.racers.progress
//      div.bar1(no)
//      div.bar2
//    div.block_buttons.collapsible

function generate_scheduling_control_group(round, current, timer_state) {
  var show_checkins = round.round == 1 && round.heats_scheduled == 0;

  var control_group = $('<div class="control_group scheduling_control"></div>')
    .attr("data-roundid", round.roundid)
    .appendTo("#" + round.category + "-group")
    .append(
      $('<h3 class="roundclass"></h3>')
        .text(round.name)
        .prepend('<img data-name="triangle" src="img/triangle_east.png"/>')
    )
    .append(
      $('<div class="collapsible"/>').append(
        "<p>" +
        (show_checkins
          ? '<span data-name="roster_size"></span> racer(s), ' +
          '<span data-name="n_passed"></span> passed, ' +
          '<span data-name="n_registered"></span> registered, ' +
          '<span data-name="scheduled"></span> in schedule.' +
          "<br/>"
          : "") +
        '<span data-name="n_heats_scheduled"></span> heats scheduled, ' +
        '<span data-name="n_heats_run"></span> run.' +
        "</p>"
      )
    )
    .append(
      '<div class="racers heats progress">' +
      (show_checkins
        ? "<div class='bar2'>" +
        "<div class='bar1'></div>" +
        "</div>" +
        "</div>"
        : "") +
      (round.heats_scheduled != 0 ? "<div class='bar1'></div>" : "") +
      "</div>"
    )
    .append($('<div data-name="buttons" class="block_buttons collapsible"/>'));

  if (round["next-round"]) {
    control_group
      .find("h3.roundclass")
      .append('<div class="next_tag">NEXT</div>');
  }

  control_group.find(".collapsible").hide();
  control_group.on("click", function () {
    var closed = control_group.find(".collapsible").css("display") == "none";
    // Don't want the current round to collapse like this...

    $("img[data-name=triangle]").attr("src", "img/triangle_east.png");
    $(".collapsible").slideUp(200);

    if (closed) {
      control_group
        .find("img[data-name=triangle]")
        .attr("src", "img/triangle_south.png");
      control_group.find(".collapsible").slideDown(200);
    }
  });

  inject_into_scheduling_control_group(round, current, timer_state);
}

// This is the double-wide section describing the current round, at the top of the page
function generate_current_round_control_group(round, current, timer_state) {


  // This is the double-wide section describing the current round, at the top of the page
  var $roundTitle = $('<h3 class="roundclass" style="width: max-content;"></h3>');
  $roundTitle.append('<img data-name="triangle" src="img/triangle_east.png"/>');

  // Capitalize and wrap each word in a span
  var spanified = round.name.split(/\s+/).map(word => {
    // Retain punctuation like commas, but capitalize cleanly
    let base = word.replace(/[^a-zA-Z]/g, '');
    let cap = base.charAt(0).toUpperCase() + base.slice(1).toLowerCase();
    let suffix = word.match(/[^a-zA-Z]+$/); // punctuation like ","
    return `<span class="word">${cap}${suffix ? suffix[0] : ''}</span>`;
  }).join(' ');

  $roundTitle.append(spanified);

  var control_group = $('<div class="control_group scheduling_control"></div>')
    .attr("data-roundid", round.roundid)
    .appendTo("#now-racing-group")
    // .append($('<h3 class="roundclass"></h3>').text(round.name))
    .append($roundTitle)
    .append(
      $("<div class='heat-text'/>")
        .append(
          $(
            "<p>" +
            '<span data-name="n_heats_scheduled"></span> heats scheduled, ' +
            '<span data-name="n_heats_run"></span> run.' +
            "</p>"
          )
        )
        .append('<div class="heat_number"/>')
    )
    .addClass("current")
    .append("<div class='heat-lineup'></div>");

  inject_into_scheduling_control_group(round, current, timer_state);
}

function reason_for_schedule_change(round) {
  var why = $("<ul/>");
  for (var a = 0; a < round.adjustments.length; ++a) {
    var who = round.adjustments[a];
    var li = $("<li/>")
      .appendTo(why)
      .append($("<span/>").text(pinnyDisplay(who.carnumber)))
      .append(" ")
      .append($("<span/>").text(who.firstname + " " + who.lastname));
    if (who.why == "unscheduled") {
      li.append(" isn't in the schedule.");
    } else {
      li.append(" is in the schedule but not the racing group.");
    }
  }
  return why;
}

// Injects new values into an existing scheduling control group.  The
// available control buttons get rewritten entirely.
function inject_into_scheduling_control_group(round, current, timer_state) {
  var control_group = $("[data-roundid=" + round.roundid + "]");

  inject_progress_text(control_group, round);
  inject_progress_bars(control_group, round);

  var buttons = control_group.find("[data-name=buttons]");
  if (round.roundid == current.roundid && round.roundid > 0) {
    buttons = $("#now-racing-group-buttons");
  }
  buttons.empty();
  buttons.parent().removeClass("adjustment-needed");

  if (round.roundid == -1) {
    buttons.append(
      '<input type="button"' +
      ' onclick="handle_master_next_up()" value="Next Up"/>'
    );
  } else {
    if (round.heats_scheduled > 0 && round.heats_run == 0) {
      if (round.adjustments && round.adjustments.length > 0) {
        buttons
          .append(
            $('<div class="late-arrival-prompt"></div>')
              .append(
                "<p>The race schedule needs to be regenerated because:</p>"
              )
              .append(reason_for_schedule_change(round))
              .append("<p>Start by removing the existing race schedule.</p>")
          )
          .parent()
          .addClass("adjustment-needed");
      }
      buttons.append(
        '<input type="button"' +
        ' onclick="handle_unschedule_button(' +
        round.roundid +
        ", '" +
        String(round["class"]).replace(/"/g, "&quot;").replace(/'/g, "\\'") +
        "', '" +
        round.round +
        '\')"' +
        ' value="Unschedule"/>'
      );
    }
    if (round.heats_scheduled == 0 && round.unscheduled > 0) {
      if (timer_state.lanes != "" && timer_state.lanes > 0) {
        buttons.append(
          '<input type="button"' +
          ' onclick="show_schedule_modal(' +
          round.roundid +
          ')"' +
          ' value="Schedule"/>'
        );
      } else {
        buttons.append(
          "<p>Can't schedule heats, because the number of lanes hasn't" +
          " been determined.<br/>" +
          "Enter the number of lanes on the " +
          "<a href='settings.php'>Settings</a> page.</p>"
        );
      }
    }
    if (
      round.adjustments &&
      round.adjustments.length > 0 &&
      round.heats_run > 0
    ) {
      buttons
        .append(
          $('<div class="late-arrival-prompt"></div>')
            .append("<p>The race schedule needs to be adjusted because:</p>")
            .append(reason_for_schedule_change(round))
        )
        .append(
          '<input type="button" class="late-arrival-button"' +
          ' onclick="handle_reschedule_button(this, ' +
          round.roundid +
          ')"' +
          ' value="Adjust Schedule"/>'
        )
        .append(
          '<div class="adjustment-in-progress-message hidden">Schedule adjustment in progress</div>'
        )
        .parent()
        .addClass("adjustment-needed");
    }

    // Pull-Forward entry button — only the running round, only while there
    // are unraced heats. Sends the operator to the dedicated pull-forward.php
    // page where they pick a racer, see the simulated cascade, and Apply.
    if (round.roundid == current.roundid &&
        round.heats_scheduled > round.heats_run) {
      buttons.append(
        '<input type="button" class="pull-forward-button"' +
        ' onclick="window.location=\'pull-forward.php\'"' +
        ' title="Drop a racer from the schedule and pull replacements forward from later heats."' +
        ' value="Pull Forward…"/>'
      );
    }

    // Pull-forward undo button
    if (g_pull_forward_undo && g_pull_forward_undo.roundid == round.roundid) {
      var pulse = (typeof g_pf_pulse_until !== 'undefined' &&
                   Date.now() < g_pf_pulse_until) ? ' pull-forward-undo-pulse' : '';
      buttons.append(
        '<input type="button" class="pull-forward-undo-button' + pulse + '"' +
        ' onclick="undoPullForward(' + round.roundid + ')"' +
        ' title="Available until any moved heat is raced. Once a moved heat records a result, this button disappears."' +
        ' value="Undo Pull Forward"/>'
      );
    }

    if (
      round.heats_scheduled == 0 &&
      round.heats_run == 0 &&
      (round.round > 1 || round.aggregate)
    ) {
      buttons.append(
        '<input type="button"' +
        ' onclick="handle_delete_round_button(' +
        round.roundid +
        ", '" +
        String(round["class"]).replace(/"/g, "&quot;").replace(/'/, "\\'") +
        "', " +
        round.round +
        ')"' +
        ' value="Delete Round"/>'
      );
    }

    if (round.roundid != current.roundid) {
      // TODO: Don't offer 'race' choice for single roundid under master scheduling
      if (round.heats_run > 0) {
        buttons.append(
          '<input type="button"' +
          ' onclick="handle_make_changes_button(' +
          round.roundid +
          ')"' +
          ' value="Make Changes"/>'
        );
      } else if (
        round.heats_scheduled > 0 &&
        round.heats_run < round.heats_scheduled
      ) {
        buttons.append(
          '<input type="button"' +
          ' onclick="handle_race_button(' +
          round.roundid +
          ')"' +
          ' value="Race"/>'
        );
      }
    }
    if (round.heats_run > 0) {
      buttons.append(
        '<input type="button"' +
        ' onclick="handle_purge_button(' +
        round.roundid +
        ", " +
        round.heats_run +
        ')"' +
        ' value="Repeat Round"/>'
      );
    }

    // TODO: AND there isn't already a next round or aggregate round with
    // finishtimes...
    // TODO: Un-generate a round?  GPRM allows deleting rounds, but
    // apparently not the first round.
    if (
      false &&
      round.heats_scheduled > 0 &&
      round.heats_run == round.heats_scheduled
    ) {
      buttons.append(
        '<input type="button"' +
        ' onclick="show_new_round_modal(' +
        round.roundid +
        ')"' +
        ' value="New Round"/>'
      );
    }
  }
}

function generate_current_heat_racers(new_racers, current, nlanes) {
  var racers = g_current_heat_racers;
  // g_current_heat is the heat shown in the current heat field.
  // If that differs from the actual current round, then stick with the g_current_heat for the next
  // several seconds.
  if (
    (g_current_heat.roundid != current.roundid ||
      g_current_heat.heat != current.heat) &&
    g_current_heat.hold_until == 0 &&
    current.heat_results.length > 0
  ) {
    console.log(
      "Transitioning from " +
      g_current_heat.roundid +
      ":" +
      g_current_heat.heat +
      " to " +
      current.roundid +
      ":" +
      current.heat
    );
    g_current_heat.hold_until = Date.now() + 10 * 1000; // 10 seconds
  }

  if (racers.length == 0 && new_racers.length == 0) {
    return;
  }
  var holding = Date.now() < g_current_heat.hold_until;

  $("#now-racing-group .heat_number")
    .empty()
    .append(
      "<h3>Heat " + current.heat + " of " + current.heats_scheduled + "</h3>"
    );
  var heat_lineup = $("#now-racing-group .heat-lineup")
    .empty()
    .append(
      $("<div class='racing'/>").append(
        "<table>" +
        "<tr>" +
        "<th>Lane</th>" +
        "<th>Car</th>" +
        "<th>Racer</th>" +
        "<th>" +
        (current.use_points ? "Place" : "Time") +
        "</th>" +
        "<th>Action</th>" +
        "</tr>" +
        "</table>"
      )
    );
  if (holding) {
    heat_lineup
      .append("<div class='now-racing-spacer'/>")
      .append(
        $("<div class='staging'/>").append(
          "<table>" +
          "<tr>" +
          "<th colspan='2'>Staging</th>" +
          "</tr>" +
          "</table>"
        )
      );
  }
  var racers_table = $("#now-racing-group table").first();
  var next_table = $("#now-racing-group table").slice(1);

  if (!holding) {
    g_current_heat.roundid = current.roundid;
    g_current_heat.heat = current.heat;
    g_current_heat.hold_until = 0;
    g_current_heat_racers = new_racers;
    racers = new_racers;
  }

  // Add check for completed round
  function isRoundCompleted(roundid) {
    let completed = false;
    $.ajax({
      url: 'action.php',
      type: 'POST',
      data: {
        action: 'round.check_complete',
        roundid: roundid
      },
      async: false,
      success: function (data) {
        completed = data.completed;
        // console.log("Round completion check response:", completed);
        if (completed === true) {
          // disableSimulationMode();
        }
      }
    });
    return completed;
  }

  for (var lane = 1; lane <= nlanes; ++lane) {
    var r = racers.find(function (rr) {
      return rr.lane == lane;
    });
    var hr = false;
    var nr = false;
    if (holding) {
      hr = current.heat_results.find(function (h) {
        return h.lane == lane;
      });
      nr = new_racers.find(function (n) {
        return n.lane == lane;
      });
    }

    var result = "";
    if (r) {
      result = current.use_points ? r.finishplace : r.finishtime;
    }
    if (holding && hr) {
      result = current.use_points ? hr.place : hr.time;
    }
    racers_table.append(
      "<tr><td>" +
      lane +
      "</td>" +
      "<td>" +
      (r ? r.carnumber : "") +
      "</td>" +
      '<td class="racer-name">' +
      (r ? r.name : "") +
      "</td>" +
      "<td>" +
      result +
      "</td>" +
      (r && !result ? 
        '<td><button onclick="handleRacerDNF(' + r.racerid + ', ' + current.roundid + ', ' + current.heat + 
        ')" class="dnf-button" style="background-color:#ff6b35; color:#fff; border:none; padding:4px 8px; border-radius:3px; font-size:12px; cursor:pointer;">DNF</button></td>' :
        '<td></td>') +
      "</tr>"
    );
    if (holding) {
      next_table.append(
        "<tr>" +
        "<td>" +
        (nr ? nr.carnumber : "&nbsp;") +
        "</td>" +
        '<td class="racer-name">' +
        (nr ? nr.name : "") +
        "</td>" +
        "</tr>"
      );
    }
  }
}

// For master scheduling, make a synthetic round data structure by calculating
// totals across all the rounds records for the highest round number.  (I.e., if
// there are round 2 rounds, only total them and exclude the round 1 rounds.)
function calculate_totals(rounds) {
  var max_round = -1;
  for (var i = 0; i < rounds.length; ++i) {
    max_round = Math.max(max_round, rounds[i].round);
  }

  var total_roster_size = 0;
  var total_passed = 0;
  var total_racers_scheduled = 0;
  var total_heats_scheduled = 0;
  var total_heats_run = 0;
  for (var i = 0; i < rounds.length; ++i) {
    var round = rounds[i];
    if (round.round == max_round) {
      total_roster_size += round.roster_size;
      total_passed += round.passed;
      total_racers_scheduled += round.passed - round.unscheduled;
      total_heats_scheduled += round.heats_scheduled;
      total_heats_run += round.heats_run;
    }
  }
  return {
    round: max_round,
    roster_size: total_roster_size,
    passed: total_passed,
    scheduled: total_racers_scheduled,
    heats_scheduled: total_heats_scheduled,
    heats_run: total_heats_run,
  };
}

function offer_new_rounds(rounds, classes) {
  if (g_new_round_modal_open) {
    console.log(
      "Skipping offer_new_rounds because g_new_round_modal_open is set"
    );
    return;
  }

  // What we really want to look at is the highest round for each
  // class, and then decide whether that round was completed or not.

  var highest_rounds = {}; // { classid => highest_round }
  for (var i = 0; i < rounds.length; ++i) {
    var round = rounds[i];
    var classid = round.classid;
    if (
      highest_rounds[classid]
        ? highest_rounds[classid].round < round.round
        : true
    ) {
      highest_rounds[classid] = round;
    }
  }

  var completed_rounds = [];
  for (var classid in highest_rounds) {
    var round = highest_rounds[classid];
    if (round.heats_scheduled > 0 && round.heats_scheduled == round.heats_run) {
      var cl = find_by_classid(classes, classid);
      round.subgroups = cl.subgroups;
      completed_rounds.push(round);
    }
  }

  g_completed_rounds = completed_rounds;

  // Show or hide the block with the "Add New Rounds" button
  $("#add-new-rounds-button").toggleClass(
    "hidden",
    completed_rounds.length == 0
  );
}

function process_coordinator_poll_json(json) {
  json["current-heat"].heat_results = [];
  for (var i = 0; i < json["heat-results"].length; ++i) {
    json["current-heat"].heat_results.push(json["heat-results"][i]);
  }
  $("#now-racing-group-buttons").empty();
  update_for_current_round(json["current-heat"]);
  update_for_last_heat(json);

  // Handle scene updates from polling
  if (json.hasOwnProperty('current-scene')) {
    var current_scene = json['current-scene'];
    if (current_scene != g_current_scene) {
      g_current_scene = current_scene;
      $("#scenes-select-coordinator")
        .val(g_current_scene == '' ? -1 : g_current_scene);
      update_scene_status_message();
    }
  }

  // Handle emergency broadcast state from polling
  // This ensures coordinator page reflects emergency status even if set elsewhere
  if (typeof check_emergency_state === 'function') {
    check_emergency_state(json);
  }

  // Pull-forward undo state
  g_pull_forward_undo = json['pull-forward-undo'] || null;

  $("#start_race_button_div").toggleClass(
    "hidden",
    !json["timer-state"]["remote-start"]
  );

  g_ready_aggregate_classes = json["ready-aggregate"];

  for (var i = 0; i < json.rounds.length; ++i) {
    // May get changed to now-racing for the current round
    json.rounds[i].category =
      json.rounds[i].heats_scheduled > json.rounds[i].heats_run
        ? "ready-to-race"
        : json.rounds[i].heats_run > 0
          ? "done-racing"
          : "not-yet-scheduled";
  }

  offer_new_rounds(json.rounds, json["classes"]);

  $("#playlist-group").toggleClass(
    "hidden",
    json["current-heat"].use_master_sched
  );

  if (json["current-heat"].use_master_sched) {
    var totals = calculate_totals(json.rounds);
    totals.roundid = -1;
    totals["class"] = totals.name = "Interleaved Schedule";
    totals.category = "master-schedule";

    if ($("#master-schedule-group .control_group").length == 0) {
      $("#master-schedule-group").empty();
      generate_scheduling_control_group(
        totals,
        json["current-heat"],
        json["timer-state"]
      );
    } else {
      inject_into_scheduling_control_group(
        totals,
        json["current-heat"],
        json["timer-state"]
      );
    }
    $("#schedule-and-race").addClass("hidden");
    $("#schedule-only").val("Make Schedule");
  } else {
    $("#master-schedule-group").empty();
    $("#schedule-and-race").removeClass("hidden");
    $("#schedule-only").val("Schedule Only");
  }
  // The "Schedule + Race" option from the #schedule_modal shouldn't be offered
  // if we're in interleaved heats:
  $("#schedule-and-race").toggleClass(
    "hidden",
    json["current-heat"].use_master_sched
  );

  var layout = {
    "now-racing": [],
    "ready-to-race": [],
    "not-yet-scheduled": [],
    "done-racing": [],
  };
  $.each(json.rounds, function (index, round) {
    if (round.roundid == json["current-heat"].roundid) {
      json["current-heat"].heats_scheduled = round.heats_scheduled;
      round.category = "now-racing";
    }
    layout[round.category].push(round.roundid);
  });

  // matched will be true if the number and order of rounds hasn't
  // changed from what's displayed.
  var matched = true;
  for (var key in layout) {
    if (layout[key].toString() != g_rounds_layout[key].toString()) {
      matched = false;
    }
  }

  if (matched) {
    // TODO Want to remove everything except data-name="buttons"
    $.each(json.rounds, function (index, round) {
      inject_into_scheduling_control_group(
        round,
        json["current-heat"],
        json["timer-state"]
      );
    });
  } else {
    g_rounds_layout = layout;
    $(".scheduling_control_group").empty();
    g_aggregate_rounds = [];
    $.each(json.rounds, function (index, round) {
      if (round.aggregate) {
        g_aggregate_rounds.push(round.roundid);
      }
      if (round.roundid == json["current-heat"].roundid) {
        generate_current_round_control_group(
          round,
          json["current-heat"],
          json["timer-state"]
        );
      } else {
        generate_scheduling_control_group(
          round,
          json["current-heat"],
          json["timer-state"]
        );
      }
    });
  }

  if (json["current-heat"].use_master_sched) {
    $("div.master_heat_reminder").remove();
    $.each(json.rounds, function (index, round) {
      // console.log(round);
      if (round.heats_scheduled == 0) {
        $("<div class='master_heat_reminder'></div>")
          .append(
            "<span class='master_heat_msg'>&nbsp;Not scheduled&nbsp;</span>"
          )
          .append("<img src='img/trouble_triangle_small.png'/>")
          .prependTo(
            $(
              "div.control_group.scheduling_control[data-roundid=" +
              round.roundid +
              "]"
            )
          );
      }
    });
  }

  generate_timer_state_group(json["timer-state"]);

  // Get the number of lanes and current time
  const lanesCount = json["timer-state"].lanes || 0;
  const currentTime = Date.now();
  let message = json["timer-state"].message;
  let status = message.split(" ")[0];
  let timerStatus = "NOT READY";
  // Check for different states and log accordingly
  // States aligned with derbyRace.py and RACINGSTATEENGINE.md
  if (status === "CONNECTED") {
    // console.log("Connected");
    timerStatus = "Ready";
  } else if (status === "Staging") {
    // console.log("Staging");
    timerStatus = "Staging";
  } else if (status === "Race") {
    // console.log("Running");
    timerStatus = "Running";
  } else if (status === "UNCONFIGURED") {
    // console.log("Unconfigured");
    timerStatus = "NOT CONFIGURED";
  } else {
    // console.log("Disconnected");
    timerStatus = "NOT READY";
  }

  // Check if a race is currently running
  const nowRacing = json["current-heat"]["now_racing"] || false;

  // Process health status and display warnings
  const healthStatus = json["timer-state"].health_status || 'healthy';
  const healthMessage = json["timer-state"].health_message || '';
  const raceIntegrity = json["race-integrity"] || { status: 'ok' };

  // Show/hide health warning based on status
  if ((nowRacing && (healthStatus === 'critical' || healthStatus === 'warning')) ||
      raceIntegrity.status === 'warn' || raceIntegrity.status === 'error') {
    showTimerHealthWarning(healthStatus, healthMessage, raceIntegrity);
  } else if (healthStatus === 'degraded') {
    // Show degraded warning even when not racing
    showTimerHealthWarning(healthStatus, healthMessage, raceIntegrity);
  } else {
    hideTimerHealthWarning();
  }

  // Determine each lane's status using the timers array
  // Use is_online from server if available, fall back to local calculation
  const OFFLINE_THRESHOLD = json["timer-state"].server_time ? 8 : 10; // Use 8s if server-synced
  const serverTime = json["timer-state"].server_time || (currentTime / 1000);

  const tstate = json["timer-state"].timers.map((timer) => {
    // Prefer server-calculated is_online if available
    const isOnline = timer.is_online !== undefined
      ? timer.is_online
      : (timer.seconds_ago !== undefined
        ? timer.seconds_ago <= OFFLINE_THRESHOLD
        : (currentTime / 1000 - timer.last_heartbeat) <= OFFLINE_THRESHOLD);
    const timeSinceHeartbeat = timer.seconds_ago !== undefined
      ? timer.seconds_ago
      : currentTime / 1000 - timer.last_heartbeat;
    const isReady = timer.ready || false;

    // Assign lane status based on its online state and the global race status.
    // The start timer is a latched switch (HIGH = Active, LOW = Standby), not
    // an arming signal, so it gets distinct labels from the finish timers.
    let laneStatus = "NOT READY";
    if (timer.is_starter) {
      laneStatus = isOnline ? (isReady ? "Active" : "Standby") : "OFFLINE";
    } else if (isOnline) {
      if (nowRacing && status === "Race") {
        laneStatus = "Running";
      } else if (status === "Staging") {
        laneStatus = "Staging";
      } else if (isReady) {
        laneStatus = "Ready";
      }
    } else {
      laneStatus = "NOT READY";
    }

    return {
      lane: timer.is_starter
        ? `Start Timer (${timer.timerID || "STARTER"})`
        : `Lane ${timer.lane} Timer (${timer.timerID || "Unknown"})`,
      ready: isReady,
      online: isOnline,
      status: laneStatus,
      lastHeartbeat: isNaN(timeSinceHeartbeat)
        ? "Unknown"
        : `${Math.round(timeSinceHeartbeat)}`,
      is_starter: timer.is_starter || false,
    };
  });

  // Separate start timer from lane timers
  const startTimer = tstate.find(t => t.is_starter);
  const laneTimers = tstate.filter(t => !t.is_starter);

  // Build ordered array: starter first (or placeholder if missing), then lanes
  let orderedTimers = [...laneTimers];
  if (startTimer) {
    orderedTimers.unshift(startTimer);
  } else {
    // No start timer entry - show placeholder with manual trigger
    orderedTimers.unshift({
      lane: "Start Timer",
      ready: false,
      online: false,
      status: "NOT DETECTED",
      lastHeartbeat: "-",
      is_starter: true,
    });
  }

  // Determine if manual start button should be shown
  const showManualStart = !startTimer || !startTimer.online;

  // Generate the table dynamically
  generate_timer_capture_status_table(orderedTimers, showManualStart);

  function generate_timer_capture_status_table(timers, showManualStart) {
    const tbody = document.getElementById("timer-statuses");
    tbody.innerHTML = ""; // Clear existing rows

    timers.forEach((timer) => {
      const row = document.createElement("tr");

      // Lane/Timer Label
      const labelCell = document.createElement("td");
      labelCell.className = "timer-label";
      labelCell.textContent = timer.lane;

      // isOnline Cell
      const isOnlineCell = document.createElement("td");
      isOnlineCell.className = timer.online ? "timer-online" : "timer-offline";
      isOnlineCell.textContent = timer.online == true ? "Online" : "OFFLINE";

      // Status/Is-Ready Cell - show Manual Start button for offline start timer
      const statusCell = document.createElement("td");
      if (timer.is_starter && showManualStart) {
        // Start timer is offline - show Manual Start button instead of status text
        statusCell.className = "timer-manual-start-cell";
        const btn = document.createElement("button");
        btn.textContent = "Start";
        btn.className = "manual-start-btn";
        btn.onclick = handle_manual_start_trigger;
        statusCell.appendChild(btn);
      } else {
        // Normal status display
        if (timer.online && timer.status === "Running") {
          statusCell.className = "timer-online"
        } else if (!timer.online) {
          statusCell.className = "timer-offline";
        } else if (timer.status === "Staging") {
          statusCell.className = "timer-staging";
        } else if (timer.status === "Running") {
          statusCell.className = "timer-running";
        } else if (timer.status === "Ready" || timer.status === "Active") {
          statusCell.className = "timer-ready";
        } else {
          statusCell.className = "timer-not-ready";
        }
        statusCell.textContent = timer.status;
      }

      let convertedTime = formatTimeAgo(timer.lastHeartbeat);
      // Last Heartbeat Cell
      const heartbeatCell = document.createElement("td");
      heartbeatCell.textContent = convertedTime;

      // Append cells to the row
      row.appendChild(labelCell);
      row.appendChild(isOnlineCell);
      row.appendChild(statusCell);
      row.appendChild(heartbeatCell);

      // Append row to the table body
      tbody.appendChild(row);
    });
  }

  // Helper function to format time ago
  function formatTimeAgo(timeAgoInSeconds) {
    if (isNaN(timeAgoInSeconds)) {
      return "Unknown";
    }

    const seconds = timeAgoInSeconds % 60;
    const minutes = Math.floor(timeAgoInSeconds / 60) % 60;
    const hours = Math.floor(timeAgoInSeconds / 3600) % 24;
    const days = Math.floor(timeAgoInSeconds / 86400) % 30;
    const months = Math.floor(timeAgoInSeconds / (86400 * 30)) % 12;
    const years = Math.floor(timeAgoInSeconds / (86400 * 365));

    let parts = [];
    if (years > 0) parts.push(`${years}y`);
    if (months > 0) parts.push(`${months}mo`);
    if (days > 0) parts.push(`${days}d`);
    if (hours > 0) parts.push(`${hours}h`);
    if (minutes > 0) parts.push(`${minutes}m`);
    if (seconds > 0 || parts.length === 0) parts.push(`${seconds}s`);

    return parts.join(' ') + ' ago';
  }


  generate_replay_state_group(json["replay-state"]);

  generate_current_heat_racers(
    json.racers,
    json["current-heat"],
    json["timer-state"].lanes
  );

  if (json["current-heat"].roundid == -100 && json["current-heat"].now_racing) {
    $("#now-racing-group")
      .empty()
      .append(
        $(
          "<h3 id='timer-testing-herald'>Simulated racing in progress</h3>"
        ).append(
          "<input class='stop-test' type='button'" +
          " onclick='handle_stop_testing();' value='Stop'/>"
        )
      );
  } else if (json["refused-results"] > 0) {
    $("#now-racing-group")
      .empty()
      .append(
        $("<div id='timer-testing-herald'></div>").append(
          $("<h3></h3>")
            .append($("<span></span>").text(json["refused-results"]))
            .append(
              json["refused-results"] == 1
                ? " unexpected result from timer has been received."
                : " unexpected results from timer have been received."
            )
        )
      );
  } else {
    $("#timer-testing-herald").remove();
  }

  $("#not-racing-warning").toggleClass(
    "hidden",
    json["current-heat"]["now_racing"]
  );

  $("#playlist-start").toggleClass(
    "hidden",
    !(
      json["current-heat"].roundid == -1 &&
      json.rounds.some((r) => r["next-round"])
    )
  );

  // (now-racing-group-buttons was relocated into .cc-heat-actions; the
  // former #supplemental-control-group wrapper was removed. #add-new-rounds-button
  // now manages its own visibility directly.)

  // Process device statuses
  if (json["device-status"]) {
    generate_device_status_table(json["device-status"]);
  }

  // Handle testing mode virtual timer display
  var timerState = json["timer-state"];
  if (timerState && timerState.testing_mode) {
    $("#virtual-timer-panel").removeClass("hidden");
    render_virtual_timer_display(timerState.virtual_display);
  } else {
    $("#virtual-timer-panel").addClass("hidden");
  }
}

// Render virtual timer display for testing mode
function render_virtual_timer_display(virtual_display) {
  var container = $("#virtual-lanes");
  container.empty();

  if (!virtual_display) return;

  for (var lane in virtual_display) {
    var data = virtual_display[lane];
    var ledClass = 'led-' + (data.led || 'red');

    var laneDiv = $('<div class="virtual-lane"></div>')
      .append('<span class="lane-label">Lane ' + lane + '</span>')
      .append('<div class="lane-led ' + ledClass + '"></div>')
      .append($('<div class="seven-segment"></div>').text(data.pinny || '----'))
      .append($('<div class="seven-segment"></div>').text(data.time || ''));

    container.append(laneDiv);
  }
}

var g_polling_interval;
var g_poll_pending = false;

function coordinator_poll() {
  if (typeof phantom_testing == "undefined" || !phantom_testing) {
    if (!g_poll_pending) {
      g_poll_pending = true;
      $.ajax(g_action_url, {
        type: "GET",
        data: {
          query: "poll.coordinator",
          roundid: g_current_heat.roundid,
          heat: g_current_heat.heat,
        },
        success: function (json) {
          // console.log(json);

          if (json["cease"]) {
            clearInterval(g_polling_interval);
            window.location.href = "../index.php";
            return;
          }
          if (typeof phantom_testing == "undefined" || !phantom_testing) {
            process_coordinator_poll_json(json);
          }
        },
        complete: function (jqxhr, text_status) {
          // Resume polling, whatever the outcome otherwise.
          g_poll_pending = false;
        },
      });
    }
  } else {
    console.log("NOT polling");
  }
}

$(function () {
  g_polling_interval = setInterval(coordinator_poll, 1000);
  coordinator_poll();
});


// Handle AJAX success events to show notifications - DISABLED to remove registration restrictions
/*
$(document).ajaxSuccess(function (event, xhr, options, data) {
  if (data && data.registration_status) {
    const status = data.registration_status;

    // Create or get notification container
    let notificationContainer = $('#registration-notification');
    if (notificationContainer.length === 0) {
      notificationContainer = $('<div id="registration-notification"></div>')
        .css({
          'position': 'fixed',
          'top': '20px',
          'right': '20px',
          'padding': '15px',
          'border-radius': '5px',
          'z-index': '1000',
          'max-width': '400px'
        })
        .appendTo('body');
    }

    // Style based on status
    const bgColor = status.status === 'error' ? '#ffebee' : '#e8f5e9';
    const textColor = status.status === 'error' ? '#c62828' : '#2e7d32';
    const borderColor = status.status === 'error' ? '#ef9a9a' : '#a5d6a7';

    // Update notification
    notificationContainer
      .css({
        'background-color': bgColor,
        'color': textColor,
        'border': `1px solid ${borderColor}`
      })
      .html(status.message)
      .fadeIn();

    // Auto hide after 5 seconds
    setTimeout(() => {
      notificationContainer.fadeOut();
    }, 5000);

    // Also update any status display in the racing interface
    const statusDisplay = $('#racing-status');
    if (statusDisplay.length > 0) {
      statusDisplay
        .removeClass('status-error status-success')
        .addClass(`status-${status.status}`)
        .text(status.message);
    }
  }
});
*/

function handleRacerDNF(racerid, roundid, heat) {
  if (confirm('Mark this racer as DNF (Did Not Finish)? This will give them a time of 99.999 seconds.')) {
    $.ajax('action.php', {
      type: 'POST',
      data: {
        action: 'racer.dnf',
        racerid: racerid,
        roundid: roundid,
        heat: heat
      },
      success: function (data) {
        if (data.outcome && data.outcome.code == 'success') {
          // Force a polling update to refresh the display
          coordinator_poll();
        } else {
          alert('Failed to mark racer as DNF: ' + (data.outcome ? data.outcome.description : 'Unknown error'));
        }
      },
      error: function() {
        alert('Failed to communicate with server');
      }
    });
  }
}

// =============================================================================
// RACE STATE INTEGRITY - Health Warning Display Functions
// =============================================================================

/**
 * Show timer health warning banner in the coordinator interface.
 * Displays warnings for timer offline issues and state integrity problems.
 *
 * @param {string} healthStatus - 'healthy', 'degraded', 'warning', or 'critical'
 * @param {string} healthMessage - Human-readable description of the issue
 * @param {object} raceIntegrity - Race integrity check result from PHP
 */
function showTimerHealthWarning(healthStatus, healthMessage, raceIntegrity) {
  let warningDiv = document.getElementById('timer-health-warning');

  // Create warning div if it doesn't exist
  if (!warningDiv) {
    warningDiv = document.createElement('div');
    warningDiv.id = 'timer-health-warning';
    warningDiv.className = 'health-warning';

    // Insert at the top of the timer control group
    const timerGroup = document.querySelector('.timer_control_group');
    if (timerGroup) {
      timerGroup.insertBefore(warningDiv, timerGroup.firstChild);
    } else {
      // Fallback: insert at start of main content
      const mainContent = document.querySelector('#coordinator_body') || document.body;
      mainContent.insertBefore(warningDiv, mainContent.firstChild);
    }
  }

  // Build warning message combining health and integrity issues
  let messages = [];
  if (healthMessage) {
    messages.push(healthMessage);
  }
  if (raceIntegrity && raceIntegrity.status !== 'ok' && raceIntegrity.message) {
    messages.push(raceIntegrity.message);
  }

  // Determine the most severe status
  let displayStatus = healthStatus;
  if (raceIntegrity && (raceIntegrity.status === 'error')) {
    displayStatus = 'critical';
  } else if (raceIntegrity && raceIntegrity.status === 'warn' && displayStatus !== 'critical') {
    displayStatus = 'warning';
  }

  // Update warning div classes and content
  warningDiv.className = `health-warning health-${displayStatus}`;
  warningDiv.innerHTML = '<span class="warning-icon">&#9888;</span> ';
  warningDiv.append(messages.join(' | '));
  warningDiv.style.display = 'block';
}

/**
 * Hide the timer health warning banner.
 */
function hideTimerHealthWarning() {
  const warningDiv = document.getElementById('timer-health-warning');
  if (warningDiv) {
    warningDiv.style.display = 'none';
  }
}