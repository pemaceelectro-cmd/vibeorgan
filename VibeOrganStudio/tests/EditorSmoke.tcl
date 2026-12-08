# Loaded only by the optional GUI smoke test. Never writes user documents.
proc editorSmoke {} {
    rename tk_messageBox original_messageBox
    proc tk_messageBox {args} {if {[lsearch -exact $args -type]>=0} {return yes}; error "Unexpected dialog: $args"}
    .tabs select .tabs.voice; update
    voiceReferences; update; applyReferences
    voiceMore; update; destroy .voiceMore
    set preset .tabs.voice.preset.choice
    foreach {register parameter} {{Open Flute} jetRatio Trompette reedGap Principal pressure} {
        set index [lsearch -exact [$preset cget -values] $register]
        if {$index < 0} {error "Missing $register preset"}
        $preset current $index
        event generate $preset <<ComboboxSelected>>
        update
        if {[string trim [studio json voice register] \"] ne $register ||
            ![winfo exists $::voiceParameterForm.knob$parameter]} {
            error "Preset $register did not populate its parameter controls"
        }
    }
    set form $::voiceParameterForm
    if {[dict get [grid info $form.entryoutputLevel] -row] != 1 ||
        [dict get [grid info $form.entrypressure] -row] != 2} {
        error "Main voicing controls are out of order"
    }
    set ::voiceParameterText(pressure) 0.75
    focus -force $form.entrypressure
    event generate $form.entrypressure <Return>
    update
    if {[dict get [join [studio voice_rows $::voiceNote]] pressure] != 0.75} {
        error "Text parameter did not apply"
    }
    set dial $form.knobpressure
    event generate $dial <ButtonPress-1> -x 18 -y 22 -rooty 100
    event generate $dial <B1-Motion> -x 18 -y 10 -rooty 80
    if {[dict get [join [studio voice_rows $::voiceNote]] pressure] != 0.75} {
        error "Dial drag committed before release"
    }
    event generate $dial <ButtonRelease-1> -x 18 -y 10 -rooty 80
    update
    if {[dict get [join [studio voice_rows $::voiceNote]] pressure] != 1.0 ||
        $::voiceParameterText(pressure) != 1.0} {
        error "Dial did not apply or synchronize the text"
    }
    # Voice-wide character: typed value, bounds, removal and the loaded character.
    if {![winfo exists $form.entrycharacterwind_pitch_cents]} {error "Flue character controls missing"}
    set ::voiceCharacterText(wander_depth) 0.01
    focus -force $form.entrycharacterwander_depth
    event generate $form.entrycharacterwander_depth <Return>
    update
    if {[dict get [join [studio voice_character]] wander_depth] != 0.01} {error "Character value did not apply"}
    set ::voiceCharacterText(wander_depth) 0.5
    event generate $form.entrycharacterwander_depth <Return>
    update
    if {[dict get [join [studio voice_character]] wander_depth] != 0.01} {error "Out-of-range character accepted"}
    $form.characterButtons.none invoke; update
    if {![catch {studio json voice character}]} {
        error "No character did not remove the object"
    }
    $form.characterButtons.factory invoke; update
    fieldsDialog voice /register {Register name}; update; $::fieldTable selection set 0; update; set ::fieldValue "Test Principal"; stageField; applyFields
    if {[fieldLookup voice /register] ne "Test Principal"} {error "Structured voice field not applied"}
    .tabs select .tabs.stop; update; refreshStop; $::sections selection set 0; refreshRanks; $::ranks selection set 0
    quickRankGain mute
    if {[lindex [lindex [studio stop_ranks 0] 0] 1] != 0} {error "Quick rank mute failed"}
    quickRankGain 0
    if {[lindex [lindex [studio stop_ranks 0] 0] 1] != 1} {error "Quick rank reset failed"}
    rankTools; update; set ::keyMidi 69; set ::keyDb -6; .rankTools.note.set invoke; update
    if {abs([studio stop_key_gain 0 0 69]+6)>.0001} {error "Key gain control"}; destroy .rankTools
    .tabs select .tabs.organ; update
    if {[keyboardCompass] ne [studio organ_compass $::division]} {error "Organ keyboard ignored its compass"}
    set originalRows [studio organ_rows]
    lassign [$::registration bbox 0] x y width height
    set clickX [expr {$x+10}]; set clickY [expr {$y+$height/2}]
    foreach time {100 180} {
        event generate $::registration <ButtonPress-1> -x $clickX -y $clickY -time $time
        event generate $::registration <ButtonRelease-1> -x $clickX -y $clickY -time [expr {$time+10}]
    }
    if {[lindex [studio organ_rows] 0 0] eq [lindex $originalRows 0 0]} {error "Organ double-click did not toggle the stop"}
    toggleRegistrationAt $clickX 0
    if {[lindex [studio organ_rows] 0 0] eq [lindex $originalRows 0 0]} {error "Heading click toggled a stop"}
    toggleRegistrationAt $clickX $clickY
    if {[studio organ_rows] ne $originalRows} {error "Second toggle did not restore the registration"}
    organTools; update; destroy .organTools
    zoneDialog; update; $::zoneTable selection set 0; update; moveZone 90 60; update; destroy .zones
    safe organ_operation add_division solo; refreshOrgan; couplerDialog; update; set ::coupler(0) 1; applyCouplers; safe organ_operation remove_division solo; refreshOrgan
    windDialog; update; destroy .wind
    set p [file join [file dirname [info nameofexecutable]] parity-smoke.mid]
    set f [open $p wb]; fconfigure $f -translation binary; puts -nonewline $f [binary format H* 4d546864000000060000000101e04d54726b0000000c009045648360450000ff2f00]; close $f
    safe organ_operation add_division solo
    safe midi_load $p
    safe organ_operation remove_division solo
    file delete $p
    refreshMidi
    .tabs select .tabs.midi
    update
    if {[.audio.division cget -values] ne {great solo}} {
        error "Keyboard divisions did not come from the MIDI project"
    }
    if {[lindex [lindex [studio midi_inputs] 0] 0] != -1} {error "Missing disabled MIDI input"}
    midiInputDialog; update
    if {![llength [$::midiInputTable children {}]]} {error "MIDI device list empty"}
    destroy .midiInput
    .transport.wet set -23
    if {abs([studio midi_wet]+23) > .01} {error "MIDI Wet/Dry slider did not update render settings"}
    foreach tab {voice stop organ} level {-31 -22 -13} {
        .tabs select .tabs.$tab; update
        if {![winfo ismapped .transport.wet]} {error "Wet/Dry hidden on $tab"}
        .transport.wet set $level
    }
    .tabs select .tabs.voice; update
    if {abs([.transport.wet get]+31) > .01} {error "Wet/Dry was not retained per workspace"}
    # Send short messages through the actual GUI dispatcher without an audio device.
    rename studio realStudio
    proc studio {args} {
        switch -- [lindex $args 0] {
            note {lappend ::testNotes [lrange $args 1 end]; return}
            prepare {
                if {[lindex $args 1] ne "midi"} {error "Expected MIDI keyboard preview"}
                return {solo great}
            }
        }
        realStudio {*}$args
    }
    set ::testNotes {}
    set ::audioReady 1; set ::audioDivisions {great}; set ::audioDivision great
    toggleNote 60
    if {$::pressed ne {60} || $::testNotes ne {{0 60 1}}} {error "First press did not latch the note"}
    toggleNote 60
    if {$::pressed ne {} || $::testNotes ne {{0 60 1} {0 60 0}}} {error "Second press did not stop the note"}
    set ::testNotes {}
    computerKeyDown 60
    computerKeyDown 60
    dict unset ::computerKeys 60
    if {$::pressed ne {60} || $::testNotes ne {{0 60 1}}} {error "Key repeat or release changed the latched note"}
    computerKeyDown 60
    dict unset ::computerKeys 60
    if {$::pressed ne {} || $::testNotes ne {{0 60 1} {0 60 0}}} {error "Second physical key press did not stop the note"}
    set ::testNotes {}
    midiInputEvent [expr {0x90 | (60 << 8) | (100 << 16)}]
    midiInputEvent [expr {0xb0 | (64 << 8) | (127 << 16)}]
    midiInputEvent [expr {0x90 | (60 << 8)}]
    if {$::testNotes ne {{0 60 1}}} {error "Sustain did not hold the note"}
    midiInputEvent [expr {0xb0 | (64 << 8)}]
    if {$::testNotes ne {{0 60 1} {0 60 0}}} {error "Sustain release did not release the note"}
    midiInputEvent [expr {0x91 | (61 << 8) | (100 << 16)}]
    midiInputEvent -1
    if {[dict size $::midiHeld] || [lindex $::testNotes end] ne {0 61 0}} {error "MIDI panic left a note held"}
    .tabs select .tabs.midi
    update
    set ::testNotes {}
    toggleNote 60
    .audio.division current [lsearch -exact [.audio.division cget -values] solo]
    event generate .audio.division <<ComboboxSelected>>
    toggleNote 60
    toggleNote 60
    midiInputEvent [expr {0x90 | (60 << 8) | (100 << 16)}]
    midiInputEvent [expr {0x80 | (60 << 8)}]
    if {$::testNotes ne {{1 60 1} {1 60 0} {0 60 1} {0 60 0} {0 60 1} {0 60 0}}} {
        error "MIDI keyboard did not follow the chosen division: $::testNotes"
    }
    .tabs select .tabs.voice
    update
    .tabs select .tabs.midi
    update
    if {[.audio.division get] ne "solo" ||
        [keyboardCompass] ne [studio organ_compass solo midi]} {
        error "MIDI keyboard division or compass was lost"
    }
    rename studio {}; rename realStudio studio
    .tabs select .tabs.voice
    update
    drawVoiceMonitor {1 {} {} {0 1 0} {0 .5 1} 12 1 440 440 1 1}
    if {![llength [.tabs.voice.scope find withtag live]]} {error "Embedded voice monitor did not draw"}
    clearScope
    .tabs select .tabs.midi; update
    if {abs([.transport.wet get]+23) > .01} {error "MIDI Wet/Dry slider lost project setting"}
    .transport.room invoke
    if {[studio midi_wet] ne "auto"} {error "Room default did not restore MIDI auto wet"}
    pianoEditor; update
    if {![winfo ismapped .piano.body.x] || ![winfo ismapped .piano.body.y]} {error "Piano roll scrollbars are missing"}
    set canvas .piano.body.c
    set oldZoom $::rollZoom
    set point 420
    set oldTick [expr {([$canvas canvasx $point]-65)*$::rollPPQ/$oldZoom}]
    event generate $canvas <MouseWheel> -x $point -y 150 -delta 120
    set newTick [expr {([$canvas canvasx $point]-65)*$::rollPPQ/$::rollZoom}]
    if {$::rollZoom <= $oldZoom || abs($newTick-$oldTick)>$::rollPPQ/$::rollZoom} {
        error "Mouse wheel did not zoom around the pointer"
    }
    set oldX [$canvas canvasx 0]; set oldY [$canvas canvasy 0]
    rollPress 400 170; rollMove 340 110; rollRelease 340 110
    if {[$canvas canvasx 0] <= $oldX || [$canvas canvasy 0] <= $oldY} {
        error "Dragging empty space did not pan both axes"
    }
    destroy .piano
    rename studio realStudio
    proc studio {args} {
        switch -- [lindex $args 0] {
            midi_playing {return $::testPlaying}
            midi_paused {return $::testPaused}
            midi_pause_resume {set ::testPaused [expr {!$::testPaused}]; return Playback}
            midi_play_stop {
                set ::testPlaying [expr {!$::testPlaying}]
                set ::testPaused 0
                set ::testPlaybackDb [lindex $args 1]
                return Playback
            }
            audio_gain {set ::testVolumeArgs [lrange $args 1 end]; return ""}
            stop_audio {set ::testPlaying 0; set ::testPaused 0; return Stopped}
        }
        realStudio {*}$args
    }
    set ::testPlaying 0
    set ::testPaused 0
    syncMidiTransport
    foreach {workspace db} {voice -10.5 stop -11.5 organ -13.5 midi -12.5} {
        .tabs select .tabs.$workspace; update
        .transport.volume set $db
        if {$::volumeLabel($workspace) ne "$db dB" ||
            $::testVolumeArgs ne [list $workspace $db]} {error "Volume did not update for $workspace"}
        if {[winfo x .transport.volume] >= [winfo x .transport.wet]} {error "Volume is not left of Wet/Dry"}
    }
    .tabs select .tabs.voice; update
    if {[.transport.volume get] != -10.5} {error "Voice volume was not restored"}
    .tabs select .tabs.midi; update
    set pause .tabs.midi.actions.pause
    if {[$pause cget -state] ne "disabled"} {error "Pause enabled while stopped"}
    .tabs.midi.actions.play invoke
    if {$::testPlaybackDb != -12.5} {error "MIDI did not start at the tab volume"}
    if {[.tabs.midi.actions.play cget -text] ne "Stop"} {error "Play button did not switch to Stop"}
    $pause invoke
    if {!$::testPaused || [$pause cget -text] ne "Resume"} {error "Pause did not switch to Resume"}
    $pause invoke
    if {$::testPaused || [$pause cget -text] ne "Pause"} {error "Resume did not switch to Pause"}
    .tabs.midi.actions.play invoke
    if {[.tabs.midi.actions.play cget -text] ne "Play"} {error "Stop button did not switch to Play"}
    .tabs.midi.actions.play invoke
    halt
    if {[.tabs.midi.actions.play cget -text] ne "Play"} {error "Shared Stop did not restore Play"}
    rename studio {}; rename realStudio studio
    pianoEditor; update; set ::rollTick 240; rollTempo 100; automationDialog; update; set ::autoDepth(0) .03; applyAutomation; update
    # Exercise note editing and undo through the same command used by drag/drop.
    safe midi_edit note -1 0 0 72 480 960 100; rollRefresh; safe midi_edit note 1 0 0 73 480 960 100; rollRefresh
    if {[lindex [lindex [studio midi_note_rows] 1] 2]!=73} {error "Note edit failed"}
    set originalRoutes [studio midi_routes]
    safe midi_route 0 Muted
    safe midi_edit undo
    if {[studio midi_routes] ne $originalRoutes ||
        [lindex [studio midi_note_rows] 1 2] != 73} {error "Route undo also changed notes"}
    safe midi_route_group track 0 Muted
    safe midi_edit undo
    if {[studio midi_routes] ne $originalRoutes ||
        [lindex [studio midi_note_rows] 1 2] != 73} {error "Group route undo also changed notes"}
    safe midi_edit undo; rollRefresh; if {[lindex [lindex [studio midi_note_rows] 1] 2]!=72} {error "Undo failed"}
    set ::rollSelection 1; rollDelete; if {[llength [studio midi_note_rows]]!=1} {error "Note delete failed"}
    destroy .piano
    .tabs.midi.actions.reg invoke
    update
    set tabs .mreg.divisions
    if {[llength [$tabs tabs]] != 2} {error "MIDI registration did not show both divisions"}
    $tabs select $tabs.dgreat
    update
    set stop $tabs.dgreat.c.cards.stop0
    set initial [studio midi_registration]
    $stop invoke
    if {[lindex [studio midi_registration] 0 0] eq [lindex $initial 0 0] ||
        [lrange [studio midi_registration] 1 end] ne [lrange $initial 1 end]} {
        error "MIDI registration card did not toggle only its own stop"
    }
    $stop invoke
    if {[studio midi_registration] ne $initial} {error "MIDI stop state was not restored"}
    $tabs select $tabs.dsolo
    .mreg.actions.audition invoke
    if {$::midiKeyboardDivision ne "solo"} {error "Registration did not select the audition division"}
    .mreg.actions.couplers invoke
    update
    set couplers [studio coupler_rows midi]
    .couplers.c0 invoke
    .couplers.apply invoke
    if {[studio coupler_rows midi] eq $couplers} {error "MIDI registration couplers did not apply"}
    .mreg.actions.couplers invoke
    .couplers.c0 invoke
    .couplers.apply invoke
    if {[studio coupler_rows midi] ne $couplers} {error "MIDI coupler was not restored"}
    destroy .mreg
    midiEvents; update; destroy .events; routeDialog; update; $::routeTable selection set 0; .routes.actions.track invoke; destroy .routes
    rename tk_messageBox {}; rename original_messageBox tk_messageBox
    puts "Extended editor GUI smoke: voice presets and dials, structured fields, reference notes, rank gains, zone placement, couplers, wind, MIDI registration, note editing, undo, tempo, automation and routes passed"
}
