# Optional GUI test. Use an isolated VIBEORGAN_STUDIO_AUDIO_PREFS path and a virtual audio sink.
proc editorSmoke {} {
    set path $::env(VIBEORGAN_STUDIO_AUDIO_PREFS)
    if {[info exists ::env(VIBEORGAN_SCOPE_RESTART)]} {
        if {[lindex [studio audio_settings] 1]!=512} {error "Saved buffer not restored"}
        set id [lindex [studio audio_settings] 0]
        if {$id<0} {error "Saved device not restored"}
        if {$::startupAudioStatus ne "Saved audio settings restored"} {error "Restore status incorrect"}
        puts "Audio preferences restored by a new process"
        return
    }
    audioDialog; update
    set found 0
    foreach row [$::audioTable children {}] {
        lassign [$::audioTable item $row -values] id name api supported
        if {$id>=0 && $supported eq "Yes"} {$::audioTable selection set $row; set found 1; break}
    }
    if {!$found} {error "No compatible virtual stereo device"}
    set ::audioBuffer 512; applyAudioSettings
    if {![file exists $path] || [lindex [studio audio_settings] 1]!=512} {error "Audio preferences not saved"}
    .tabs select .tabs.voice; update; scopeDialog; update
    prepare; note 69 1
    set deadline [expr {[clock milliseconds]+8000}]
    while {[clock milliseconds]<$deadline} {
        after 100; update; updateAudioMonitor
        if {[llength $::scopeData] && [lindex $::scopeData 6]} {break}
    }
    if {![llength $::scopeData] || ![lindex $::scopeData 6]} {error "Live dry pitch did not lock: $::scopeTuner"}
    set data $::scopeData
    foreach mode {Dry {Wet / Left} {Wet / Right} {Wet / Stereo}} {
        set ::scopeMode $mode; set ::scopeNormalize 1; drawScope
        if {[llength [.monitor.c find withtag waveform]] != [expr {$mode eq "Wet / Stereo"?2:1}]} {error "Missing trace: $mode"}
        if {![string match {*Normalized*} $::scopeInfo]} {error "Normalization label missing"}
        set ::scopeNormalize 0; drawScope
        if {![string match {*Absolute*} $::scopeInfo]} {error "Absolute mode label missing"}
        if {$data ne $::scopeData} {error "Drawing modified audio samples"}
    }
    puts "Live waveform locked: $::scopeTuner; four sources, shared trigger, both scales passed"
    note 69 0; halt; destroy .monitor
}
