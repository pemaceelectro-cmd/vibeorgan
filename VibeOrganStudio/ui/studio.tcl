# Presentation only. All document operations, MIDI scheduling and DSP live in C++.
package require Tk 8.6
wm title . "VibeOrgan Studio"
if {[tk windowingsystem] eq "win32"} {
    set iconFile [file join [file dirname [info script]] VibeOrgan.ico]
    if {[file isfile $iconFile]} {
        wm iconbitmap . -default $iconFile
    }
}
wm geometry . 1080x760
wm minsize . 760 540

# Monochrome design tokens, shared with the Python Studio (python/ui_common.py)
# and the plugin console: light editing surfaces, graphite bands and plots.
set paper #f3f3f3
set surface #ffffff
set sunken #e9e9e9
set rule #cfcfcf
set ink #1c1c1c
set muted #6a6a6a
set graphite #262626
set graphiteHi #3c3c3c
set onGraphite #f2f2f2
set onGraphiteMuted #b4b4b4
set focus $graphite
set plot #202020
. configure -background $paper
option add *Toplevel.background $paper
option add *Text.background $surface
option add *Text.foreground $ink
option add *Text.insertBackground $ink
option add *Text.selectBackground $graphite
option add *Text.selectForeground $onGraphite
option add *Text.relief flat
option add *Text.highlightThickness 1
option add *Text.highlightBackground $rule
option add *Text.highlightColor $graphite
option add *Listbox.background $surface
option add *Listbox.foreground $ink
option add *Listbox.selectBackground $graphite
option add *Listbox.selectForeground $onGraphite
option add *Listbox.relief flat
option add *TCombobox*Listbox.selectBackground $graphite
option add *TCombobox*Listbox.selectForeground $onGraphite

# Prefer the platform UI face; keep Tk's sizes so existing layouts hold.
foreach face {{Segoe UI} {SF Pro Text} {Helvetica Neue} Cantarell {DejaVu Sans}} {
    if {$face in [font families]} {
        foreach name {TkDefaultFont TkTextFont TkMenuFont TkHeadingFont TkCaptionFont} {
            font configure $name -family $face
        }
        break
    }
}

ttk::style theme use clam
ttk::style configure . -background $paper -foreground $ink -bordercolor $rule \
    -lightcolor $surface -darkcolor $rule -focuscolor $focus -troughcolor $sunken \
    -selectbackground $graphite -selectforeground $onGraphite -fieldbackground $surface
ttk::style map . -foreground {disabled #8c8c8c} -background {disabled #ededed active #e6e6e6} \
    -selectbackground {!focus #5a5a5a}
ttk::style configure Header.TFrame -background $graphite
ttk::style configure Header.TLabel -background $graphite -foreground $onGraphite \
    -font {TkDefaultFont 14 bold}
ttk::style configure Header.TButton -background $graphiteHi -foreground $onGraphite \
    -bordercolor #555555 -lightcolor $graphiteHi -darkcolor $graphiteHi -focuscolor $onGraphite \
    -padding {10 3}
ttk::style map Header.TButton -background {pressed #5a5a5a active #4a4a4a} \
    -lightcolor {active #4a4a4a} -darkcolor {active #4a4a4a}
ttk::style configure Section.TLabel -font {TkDefaultFont 10 bold} -foreground #3a3a3a -padding {4 3}
ttk::style configure Status.TLabel -background $sunken -foreground $muted -padding {12 4}
ttk::style configure TButton -padding {10 3} -width 0 -background $surface -bordercolor #bdbdbd \
    -lightcolor $surface -darkcolor $surface
ttk::style map TButton -background [list disabled $paper pressed #d6d6d6 active #ececec] \
    -bordercolor [list disabled #dadada focus $focus active #9a9a9a] \
    -lightcolor {pressed #d6d6d6 active #ececec} -darkcolor {pressed #d6d6d6 active #ececec}
ttk::style configure Primary.TButton -background $graphite -foreground $onGraphite \
    -bordercolor $graphite -lightcolor $graphite -darkcolor $graphite -focuscolor $onGraphite
ttk::style map Primary.TButton \
    -background [list disabled $sunken pressed #5a5a5a active #454545] \
    -lightcolor [list disabled $sunken pressed #5a5a5a active #454545] \
    -darkcolor [list disabled $sunken pressed #5a5a5a active #454545] \
    -bordercolor {disabled #dadada} -foreground {disabled #8c8c8c}
ttk::style configure TNotebook -borderwidth 0 -tabmargins {0 4 0 0}
ttk::style configure TNotebook.Tab -padding {16 6} -background $sunken -foreground $muted \
    -bordercolor $rule -lightcolor $sunken
ttk::style map TNotebook.Tab -background [list selected $paper active #dedede] \
    -foreground [list selected $ink disabled #9a9a9a] -focuscolor [list selected $paper] \
    -lightcolor [list selected $graphite] -font {selected {TkDefaultFont 10 bold}} \
    -padding {} -expand {selected {0 0 0 0}}
ttk::style configure TEntry -padding {5 3}
ttk::style map TEntry -fieldbackground [list readonly $paper disabled $paper] \
    -bordercolor [list focus $focus] -lightcolor [list focus $focus]
ttk::style configure TCombobox -padding {5 3} -arrowcolor $ink -background $surface
ttk::style map TCombobox -fieldbackground [list disabled $paper readonly $surface] \
    -background {pressed #d6d6d6 active #ececec} -foreground {disabled #8c8c8c} \
    -bordercolor [list focus $focus] -lightcolor [list focus $focus]
ttk::style map TSpinbox -fieldbackground [list readonly $paper] -bordercolor [list focus $focus]
foreach indicatorStyle {TCheckbutton TRadiobutton} {
    ttk::style configure $indicatorStyle -indicatorbackground $surface -indicatorforeground $ink
    ttk::style map $indicatorStyle -indicatorbackground [list disabled $paper pressed #d6d6d6 alternate #8c8c8c]
}
ttk::style configure TScrollbar -background #d9d9d9 -troughcolor $paper -bordercolor $paper \
    -lightcolor #d9d9d9 -darkcolor #d9d9d9 -arrowcolor #555555 -gripcount 0
ttk::style map TScrollbar -background {pressed #9a9a9a active #bdbdbd}
ttk::style configure Horizontal.TScale -troughcolor #dcdcdc -background $graphite \
    -bordercolor $graphite -lightcolor $graphiteHi -darkcolor $graphite -gripcount 0
ttk::style configure Treeview -background $surface -fieldbackground $surface \
    -rowheight [expr {[font metrics TkDefaultFont -linespace]+8}] -bordercolor $rule
ttk::style map Treeview -background [list selected $graphite] -foreground [list selected $onGraphite] \
    -bordercolor [list focus $focus]
ttk::style configure Treeview.Heading -background $sunken -foreground #3a3a3a \
    -font {TkDefaultFont 9 bold} -padding {6 3} -bordercolor $rule -lightcolor $sunken -darkcolor $rule
ttk::style map Treeview.Heading -background {pressed #d6d6d6 active #dedede}
ttk::style configure TProgressbar -background $graphite -troughcolor #dcdcdc -bordercolor #dcdcdc \
    -lightcolor $graphite -darkcolor $graphite
ttk::style configure Transport.TFrame -background $graphite
ttk::style configure Transport.TLabel -background $graphite -foreground $onGraphite
ttk::style configure Transport.TCheckbutton -background $graphite -foreground $onGraphite \
    -indicatorbackground #e0e0e0
ttk::style map Transport.TCheckbutton -background [list active $graphite] \
    -indicatorbackground {selected #a0a0a0}
# The primary transport action is inverted so it stands out on the graphite band.
ttk::style configure TransportPrimary.TButton -background $onGraphite -foreground $ink     -bordercolor $onGraphite -lightcolor $onGraphite -darkcolor $onGraphite     -font {TkDefaultFont 10 bold} -focuscolor $graphite
ttk::style map TransportPrimary.TButton -background {pressed #bdbdbd active #ffffff}     -lightcolor {pressed #bdbdbd active #ffffff} -darkcolor {pressed #bdbdbd active #ffffff}
ttk::style configure Transport.Horizontal.TScale -background #e0e0e0 -troughcolor #555555 \
    -bordercolor #555555 -lightcolor #f2f2f2 -darkcolor #c0c0c0 -gripcount 0
set status "Ready"
set startupAudioStatus [studio audio_startup_status]
if {$startupAudioStatus ne ""} {set status $startupAudioStatus}
set voiceNote 69
set selectedNote 69
set audition 1
set dryPreview 0
set meterText "Peak -inf dBFS"
set lastWorkspace ""
foreach k {voice stop organ midi} {set wetByWorkspace($k) -12; set dryByWorkspace($k) 0}
set midiProgress 0
set rankGain 1
set rankDetune 0
set breakNote 72
set decay 0
set workers 1
set wet -12
set a4 440
set temperament Equal
set division great
set audioDivision great
set audioDivisions {}
set midiKeyboardDivision ""
set audioReady 0
set preparedWorkspace ""
set pressed {}
set pressedDivision -1
set computerKeys {}
set midiDevice -1
set midiChannel All
set midiHeld {}
set midiSustain {}
set wetLabel "-12.0 dB"
set wetTimer ""
set checkoutVoice ""
set checkoutStop ""
proc safe {args} {
    if {[catch {studio {*}$args} result]} {
        set ::status $result
        tk_messageBox -icon error -title "VibeOrgan Studio" -message $result
        return -code error $result
    }
    if {$result ne ""} {set ::status $result}
    return $result
}
proc button {parent id text script} {
    ttk::button $parent.$id -text $text -command $script
    pack $parent.$id -side left -padx 2 -pady 2
}
proc sectionTitle {parent id title} {
    ttk::label $parent.$id -text $title -style Section.TLabel
    pack $parent.$id -anchor w
}
proc field {parent label variable width} {
    ttk::label $parent.l$variable -text $label
    ttk::entry $parent.e$variable -textvariable ::$variable -width $width
    pack $parent.l$variable $parent.e$variable -side left -padx 3
}
proc table {parent id columns widths height} {
    ttk::frame $parent.$id
    set w $parent.$id.t
    ttk::treeview $w -columns $columns -show headings -height $height -selectmode browse
    foreach col $columns width $widths {$w heading $col -text $col; $w column $col -width $width -minwidth 45 -stretch 1}
    ttk::scrollbar $parent.$id.y -orient vertical -command [list $w yview]
    $w configure -yscrollcommand [list $parent.$id.y set]
    pack $parent.$id.y -side right -fill y
    pack $w -fill both -expand 1
    pack $parent.$id -fill both -expand 1 -padx 4 -pady 3
    return $w
}
proc fill {w rows} {
    set selected [$w selection]
    $w delete [$w children {}]
    $w tag configure alternate -background #f3f3f3
    set i 0
    foreach row $rows {
        set tags [expr {$i % 2 ? "alternate" : ""}]
        $w insert {} end -id $i -values $row -tags $tags
        incr i
    }
    if {[llength $selected] && [$w exists [lindex $selected 0]]} {$w selection set [lindex $selected 0]}
}
proc selected {w} {set s [$w selection]; if {![llength $s]} {error "Select a row first"}; return [lindex $s 0]}
proc selectedSection {} {if {![llength [$::sections selection]]} {return 0}; return [selected $::sections]}
proc voiceId {} {return [lindex [$::voices item [selected $::voices] -values] 0]}
proc halt {} {catch {studio stop_audio}; syncMidiTransport; set ::audioReady 0; set ::pressed {}; set ::midiHeld {}; set ::midiSustain {}; set ::meterText "Peak -inf dBFS"; clearScope; paintKeyboard}
proc invalidate {} {halt}
proc refreshVoice {} {
    if {![string is integer -strict $::voiceNote] || $::voiceNote<0 || $::voiceNote>127} {return}
    .tabs.voice.summary configure -text [studio voice_name]
    refreshVoiceParameters $::voiceNote
    refreshVoicePreset .tabs.voice.preset.choice
    if {[winfo exists .monitor.c]} {refreshScopeDiagnostics}
}
proc refreshRanks {} {fill $::ranks [studio stop_ranks [selectedSection]]}
proc refreshStop {} {
    fill $::voices [studio stop_voices]
    fill $::sections [studio stop_sections]
    if {![llength [$::sections selection]]} {$::sections selection set 0}
    refreshRanks
}
proc refreshOrgan {} {
    fill $::registration [studio organ_rows]
    set ds [studio organ_divisions]
    .tabs.organ.actions.division configure -values $ds
    if {$::division ni $ds} {set ::division [lindex $ds 0]}
}
proc refreshMidi {} {
    .tabs.midi.info configure -text [studio midi_info]
    if {[currentWorkspace] eq "midi"} {
        refreshMidiKeyboard
        syncMidiWet
    }
    drawMidiPreview
}
proc drawMidiPreview {} {
    set c .tabs.midi.roll
    $c delete all
    set notes [studio midi_notes]
    if {![llength $notes]} {
        $c create text [expr {[winfo width $c]/2}] [expr {[winfo height $c]/2}] \
            -text "Load a MIDI file or open a project" -fill #cccccc
        return
    }
    set last 1
    foreach n $notes {set last [expr {max($last,[lindex $n 2])}]}
    set w [winfo width $c]
    set h [winfo height $c]
    for {set p 0} {$p<128} {incr p} {
        set y [expr {$h-(($p+1)*$h/128.0)}]
        if {$p%12==0} {$c create line 0 $y $w $y -fill #484848}
    }
    set colors {#f0f0f0 #a9a9a9 #d0d0d0 #909090 #bdbdbd}
    foreach note $notes {
        lassign $note pitch a b track
        set y [expr {$h-($pitch+1)*$h/128.0}]
        set x [expr {$a*($w-8)/double($last)+4}]
        set end [expr {max($x+1,$b*($w-8)/double($last)+4)}]
        $c create rectangle $x $y $end [expr {$y+max(2,$h/128.0)}] \
            -fill [lindex $colors [expr {$track % [llength $colors]}]] -outline {}
    }
}
proc refreshAll {} {refreshVoice; refreshStop; refreshOrgan; refreshMidi; refreshMidiRegistration}
proc initialDirectory {args} {
    if {$::examples eq ""} {return {}}
    set path [file join $::examples {*}$args]
    if {[file isdirectory $path]} {return [list -initialdir $path]}
    return {}
}
proc openDoc {kind ext} {
    set p [tk_getOpenFile {*}[initialDirectory] -filetypes [list [list "VibeOrgan document" *$ext] [list "All files" *]]]
    if {$p ne "" && [confirmReplace $kind]} {safe open $kind $p; set ::checkoutVoice ""; set ::checkoutStop ""; invalidate; refreshAll}
}
proc saveDoc {kind ext} {
    set p [tk_getSaveFile -defaultextension $ext -filetypes [list [list "VibeOrgan document" *$ext]]]
    if {$p ne ""} {safe save $kind $p}
}
proc jsonEditor {kind key} {
    if {[winfo exists .edit]} {destroy .edit}
    if {$key eq "all"} {set value [safe json $kind]} else {set value [safe json $kind $key]}
    toplevel .edit; wm title .edit "Edit $kind / $key"; wm geometry .edit 760x520
    ttk::label .edit.h -text "Edit JSON values. Apply validates the document; Cancel leaves it unchanged." -wraplength 710
    pack .edit.h -fill x -padx 6 -pady 6
    ttk::frame .edit.body; pack .edit.body -fill both -expand 1
    text .edit.body.t -wrap none -font TkFixedFont -undo 1
    ttk::scrollbar .edit.body.y -command {.edit.body.t yview}
    ttk::scrollbar .edit.body.x -orient horizontal -command {.edit.body.t xview}
    .edit.body.t configure -yscrollcommand {.edit.body.y set} -xscrollcommand {.edit.body.x set}
    grid .edit.body.t -row 0 -column 0 -sticky nsew; grid .edit.body.y -row 0 -column 1 -sticky ns; grid .edit.body.x -row 1 -column 0 -sticky ew
    grid columnconfigure .edit.body 0 -weight 1; grid rowconfigure .edit.body 0 -weight 1
    .edit.body.t insert end $value
    ttk::frame .edit.actions; pack .edit.actions -fill x
    button .edit.actions apply Apply [list applyJson $kind $key]
    button .edit.actions cancel Cancel {destroy .edit}
}
proc applyJson {kind key} {safe apply $kind $key [.edit.body.t get 1.0 end-1c]; if {$kind eq "organ" || $kind eq "stop"} {set ::checkoutVoice ""; set ::checkoutStop ""}; invalidate; destroy .edit; refreshAll}
proc loadTemplate {} {set p [tk_getOpenFile {*}[initialDirectory voices] -filetypes {{{Voice bank} *.voice.organ}}]; if {$p ne "" && [confirmReplace voice]} {safe new voice $p; set ::checkoutVoice ""; invalidate; refreshVoice}}
proc analyze {} {
    set a [safe voice_analyze $::voiceNote]
    set ::status [format "Target %.4f Hz | measured %.4f Hz | %.3f cents (indicative)" {*}[lrange $a 0 2]]
    set c .tabs.voice.scope; $c delete all
    set w [expr {max(300,[winfo width $c])}]; set h [expr {max(80,[winfo height $c])}]
    $c create line 0 [expr {$h/2}] $w [expr {$h/2}] -fill #575757
    set xy {}; set i 0; foreach x [lindex $a 3] {lappend xy [expr {$i*$w*.63/499.0}] [expr {$h/2.0-$x*$h*.42}]; incr i}
    $c create line $xy -fill #ededed -width 1.5
    set harmonics [lindex $a 4]
    set bw [expr {$w*.34/max(1,[llength $harmonics])}]
    set i 0; foreach db $harmonics {
        set x [expr {$w*.65+$i*$bw}]; set y [expr {$h-5-($h-13)*max(0,min(1,($db+60)/60.0))}]
        $c create rectangle $x $y [expr {$x+$bw*.8}] [expr {$h-5}] -fill #a6a6a6 -outline {}; incr i
    }
    set ::status "$::status | [llength $harmonics] harmonics"
}
proc propagate {} {
    if {[tk_messageBox -type yesno -icon warning -message "Copy the selected note to all 128 notes? Individual tuning offsets will be overwritten."] ne "yes"} {return}
    safe voice_propagate $::voiceNote $::decay; invalidate; refreshVoice
}
proc newOrganTemplate {} {
    set p [tk_getOpenFile {*}[initialDirectory organs compositions] -filetypes {{{Organ template} *.organ.json}}]
    if {$p ne "" && [confirmReplace organ]} {safe organ_template $p; set ::checkoutStop ""; invalidate; refreshOrgan}
}

proc importVoice {} {set paths [tk_getOpenFile -multiple 1 {*}[initialDirectory voices] -filetypes {{{Voice bank} *.voice.organ}}]; if {[llength $paths]} {safe import_voices {*}$paths; invalidate; refreshStop}}
proc importStop {} {set paths [tk_getOpenFile -multiple 1 {*}[initialDirectory stops] -filetypes {{{Stop} *.stop.json}}]; if {[llength $paths]} {safe import_stops $::division {*}$paths; invalidate; refreshOrgan}}
proc sendVoice {} {safe send_voice; invalidate; refreshStop; .tabs select .tabs.stop}
proc editLibraryVoice {} {if {![confirmReplace voice]} {return}; set ::checkoutVoice [voiceId]; safe edit_library_voice $::checkoutVoice; invalidate; refreshVoice; .tabs select .tabs.voice}
proc replaceVoice {} {if {$::checkoutVoice eq ""} {error "Open a library voice first"}; safe replace_library_voice $::checkoutVoice; invalidate; refreshStop; .tabs select .tabs.stop}
proc sendStop {} {safe send_stop $::division; invalidate; refreshOrgan; .tabs select .tabs.organ}
proc editStop {} {if {![confirmReplace stop]} {return}; set ::checkoutStop [selected $::registration]; safe edit_stop $::checkoutStop; invalidate; refreshStop; .tabs select .tabs.stop}
proc replaceStop {} {if {$::checkoutStop eq ""} {error "Open an organ stop first"}; safe replace_stop $::checkoutStop; invalidate; refreshOrgan; .tabs select .tabs.organ}
proc currentWorkspace {} {return [lindex [split [.tabs select] .] end]}
proc prepare {} {
    set k [currentWorkspace]
    if {$k eq "midi" && [midiKeyboardBusy]} {return}
    halt; set t [lsearch -exact {Equal {Quarter-comma meantone} {Werckmeister III} Vallotti Pythagorean {Fifth-comma meantone} {Sixth-comma meantone} {Kirnberger III} Kellner {Young II} {Lehman Bach}} $::temperament]
    set ::audioDivisions [safe prepare $k $::workers $::wet $::volumeDb($k) $::a4 $t $::dryPreview]
    .audio.division configure -values $::audioDivisions
    set division [lindex $::audioDivisions 0]
    switch -- $k {
        stop {set division [string trim [studio json stop division_id] {"}]}
        organ {set division $::division}
        midi {set division $::midiKeyboardDivision}
    }
    if {$division ni $::audioDivisions} {set division [lindex $::audioDivisions 0]}
    set ::audioDivision $division
    if {$k eq "midi"} {set ::midiKeyboardDivision $division}
    set ::audioReady 1; set ::preparedWorkspace $k; set ::status "Audio ready | click or play keyboard"
}
proc midiKeyboardBusy {} {
    if {![studio midi_playing]} {return 0}
    set ::status "Stop MIDI playback to audition the keyboard."
    return 1
}
proc refreshMidiKeyboard {} {
    set divisions [studio midi_keyboard_divisions]
    if {$::midiKeyboardDivision ni $divisions} {
        set ::midiKeyboardDivision [lindex $divisions 0]
    }
    .audio.division configure -values $divisions
    set ::audioDivision $::midiKeyboardDivision
    paintKeyboard
}
proc keyboardDivisionChanged {} {
    releaseMidi
    releaseKeys
    if {[currentWorkspace] eq "midi"} {set ::midiKeyboardDivision $::audioDivision}
    paintKeyboard
}
proc keyboardCompass {} {
    set workspace [currentWorkspace]
    if {$workspace eq "midi"} {
        set keys [studio organ_compass $::midiKeyboardDivision midi]
        if {[llength $keys] == 2} {return $keys}
    } elseif {$workspace eq "organ"} {
        set division [expr {$::audioReady ? $::audioDivision : $::division}]
        set keys [studio organ_compass $division]
        if {[llength $keys] == 2} {return $keys}
    }
    return {36 96}
}
proc note {n on} {
    set workspace [currentWorkspace]
    if {$on && $workspace eq "midi" && [midiKeyboardBusy]} {return}
    if {$on && $workspace in {organ midi}} {
        lassign [keyboardCompass] low high
        if {$n < $low || $n > $high} {return}
    }
    if {$on} {set ::selectedNote $n; if {[currentWorkspace] eq "voice"} {set ::voiceNote $n; refreshVoice}; if {[currentWorkspace] eq "stop"} {stopKeySelected $n}; if {!$::audition} {return}}
    if {!$::audioReady} {if {!$on} {return}; prepare}
    set d [lsearch -exact $::audioDivisions $::audioDivision]; if {$d<0} {return}
    if {$on && $n ni $::pressed} {clearScope; safe note $d $n 1; set ::pressedDivision $d; lappend ::pressed $n}
    if {!$on && $n in $::pressed} {safe note $::pressedDivision $n 0; set ::pressed [lsearch -all -inline -not -exact $::pressed $n]}
    paintKeyboard
}
proc paintKeyboard {} {
    if {![winfo exists .keyboard]} {return}
    set c .keyboard; $c delete all; set w [winfo width $c]; set h 67
    set sounding $::pressed
    dict for {key state} $::midiHeld {lappend sounding [lindex $key 1]}
    set naturals {0 2 4 5 7 9 11}; set whites {}; set blacks {}; set index 0
    lassign [keyboardCompass] low high
    set first $low; set last $high
    while {$first%12 ni $naturals} {incr first -1}
    while {$last%12 ni $naturals} {incr last}
    for {set n $first} {$n<=$last} {incr n} {if {$n%12 in $naturals} {lappend whites [list $n $index]; incr index} else {lappend blacks [list $n $index]}}
    set kw [expr {$w/double($index)}]
    foreach item $whites {lassign $item n i; set x [expr {$i*$kw}]; $c create rectangle $x 0 [expr {$x+$kw}] $h -fill [expr {$n in $sounding?"#9a9a9a":$n<$low||$n>$high?"#d6d6d6":"#ffffff"}] -outline #a8a8a8 -tags [list key$n]; if {$n%12==0} {$c create text [expr {$x+$kw/2}] 58 -text C[expr {$n/12-1}] -font {TkDefaultFont 8} -tags [list key$n]}}
    foreach item $blacks {lassign $item n i; set x [expr {($i-.31)*$kw}]; $c create rectangle $x 0 [expr {$x+.62*$kw}] 41 -fill [expr {$n in $sounding?"#707070":"#252525"}] -outline #141414 -tags [list key$n]}
    foreach item [concat $whites $blacks] {set n [lindex $item 0]; if {$n<$low || $n>$high} {continue}; $c bind key$n <ButtonPress-1> [list toggleNote $n]}
}
proc toggleNote {n} {
    note $n [expr {$n ni $::pressed}]
}
proc computerKeyDown {n} {
    if {[dict exists $::computerKeys $n]} {return}
    dict set ::computerKeys $n 1
    toggleNote $n
}
proc releaseKeys {} {
    if {$::audioReady} {foreach n $::pressed {studio note $::pressedDivision $n 0}}
    set ::pressed {}; paintKeyboard
}
proc midiLoad {} {set p [tk_getOpenFile -filetypes {{{MIDI files} {.mid .midi}}}]; if {$p ne "" && [confirmReplace midi]} {safe midi_load $p; resetMidiKeyboardAudio; refreshMidi; refreshMidiRegistration}}
proc routeDialog {} {
    if {[winfo exists .routes]} {destroy .routes}
    set rows [safe midi_routes]; set choices [safe midi_divisions]
    toplevel .routes; wm title .routes "MIDI division routing"; wm geometry .routes 560x400
    set ::routeTable [table .routes list {Track Channel Division} {100 100 200} 10]
    fill $::routeTable $rows
    ttk::frame .routes.actions; pack .routes.actions -fill x
    set ::routeDivision [lindex $choices 0]
    ttk::combobox .routes.actions.div -textvariable routeDivision -values $choices -state readonly; pack .routes.actions.div -side left
    button .routes.actions apply Assign {safe midi_route [selected $::routeTable] $::routeDivision; fill $::routeTable [studio midi_routes]}
    button .routes.actions track {Assign track} {safe midi_route_group track [selected $::routeTable] $::routeDivision; fill $::routeTable [studio midi_routes]}
    button .routes.actions channel {Assign channel} {safe midi_route_group channel [selected $::routeTable] $::routeDivision; fill $::routeTable [studio midi_routes]}
    button .routes.actions close Close {destroy .routes}
    bind $::routeTable <<TreeviewSelect>> {if {[llength [$::routeTable selection]]} {set ::routeDivision [lindex [$::routeTable item [selected $::routeTable] -values] 2]; if {$::routeDivision eq "null"} {set ::routeDivision Muted}}}
}
proc settingsDialog {} {
    if {[winfo exists .settings]} {destroy .settings}
    set rows [safe midi_settings]; toplevel .settings; wm title .settings "Offline rendering settings"; wm geometry .settings 470x420
    set ::settingTable [table .settings list {Setting Value} {180 180} 11]
    fill $::settingTable $rows; set ::settingValue ""
    ttk::frame .settings.actions; pack .settings.actions -fill x
    field .settings.actions Value settingValue 22
    button .settings.actions apply Update {set key [lindex [$::settingTable item [selected $::settingTable] -values] 0]; safe midi_setting $key $::settingValue; fill $::settingTable [studio midi_settings]}
    button .settings.actions close Close {destroy .settings}
    bind $::settingTable <<TreeviewSelect>> {if {[llength [$::settingTable selection]]} {set ::settingValue [lindex [$::settingTable item [selected $::settingTable] -values] 1]}}
}
proc exportMidi {} {set p [tk_getSaveFile -defaultextension .wav -filetypes {{{WAV audio} *.wav}}]; if {$p ne ""} {resetMidiKeyboardAudio; safe export $p}}
proc cancelBank {} {
    if {[winfo exists .calibration]} {.calibration.actions.cancel configure -state disabled}
    safe cancel
}
proc tuneBank {{mode full}} {
    if {[winfo exists .calibration]} {return}
    halt; safe voice_tune_bank $mode
    toplevel .calibration; wm title .calibration "Tune bank — $mode"; wm geometry .calibration 510x420
    set ::calProgress 0; set ::calText "Measuring at A440, nominal pressure..."
    ttk::label .calibration.title -textvariable ::calText -wraplength 470; pack .calibration.title -fill x -padx 8 -pady 6
    ttk::progressbar .calibration.progress -variable ::calProgress -maximum 128; pack .calibration.progress -fill x -padx 8 -pady 4
    set ::calTable [table .calibration results {MIDI Hz Status Cents} {60 100 120 90} 10]
    ttk::frame .calibration.actions; pack .calibration.actions -fill x
    button .calibration.actions cancel Cancel cancelBank
    button .calibration.actions apply {Apply corrections} {safe calibration_apply; closeCalibration}
    button .calibration.actions discard Discard {safe calibration_discard; closeCalibration}
    .calibration.actions.apply configure -state disabled; .calibration.actions.discard configure -state disabled
    wm protocol .calibration WM_DELETE_WINDOW cancelBank
    wm transient .calibration .; grab set .calibration
}
proc closeCalibration {} {
    if {[winfo exists .calibration]} {grab release .calibration; destroy .calibration}
    invalidate; refreshVoice
}
proc audioDialog {} {
    if {[winfo exists .audioSettings]} {raise .audioSettings; return}
    set rows [safe audio_devices]; lassign [studio audio_settings] current frames
    toplevel .audioSettings; wm title .audioSettings "Audio output"; wm geometry .audioSettings 620x370
    ttk::label .audioSettings.info -text "Stereo output, 48 kHz. Device and buffer size are saved automatically on Apply." -wraplength 580; pack .audioSettings.info -fill x -padx 8 -pady 6
    set ::audioTable [table .audioSettings devices {ID Device API Compatible} {45 250 120 90} 8]
    set display {}; set i 0; set selection -1
    foreach row $rows {lassign $row id name api supported; lappend display [list $id $name $api [expr {$supported?"Yes":"No"}]]; if {$id==$current} {set selection $i}; incr i}
    fill $::audioTable $display
    if {$selection>=0} {$::audioTable selection set $selection; $::audioTable see $selection}
    set ::audioBuffer [expr {$frames==0?"Automatic":$frames}]
    ttk::frame .audioSettings.actions; pack .audioSettings.actions -fill x -padx 6
    ttk::label .audioSettings.actions.label -text "Buffer (frames)"; pack .audioSettings.actions.label -side left
    ttk::combobox .audioSettings.actions.buffer -textvariable ::audioBuffer -state readonly -width 10 -values {Automatic 32 64 128 256 512 1024 2048 4096}; pack .audioSettings.actions.buffer -side left -padx 4
    button .audioSettings.actions apply Apply applyAudioSettings
    button .audioSettings.actions close Close {destroy .audioSettings}
    wm transient .audioSettings .
}
proc applyAudioSettings {} {
    lassign [$::audioTable item [selected $::audioTable] -values] id name api supported
    if {$supported ne "Yes"} {tk_messageBox -icon warning -message "This device does not support stereo 48 kHz output."; return}
    set result [safe audio_configure $id [expr {$::audioBuffer eq "Automatic"?0:$::audioBuffer}]]
    halt; destroy .audioSettings
    if {[string match {*not saved*} $result]} {set ::status $result; tk_messageBox -icon warning -message $result} else {set ::status "Audio output saved: $name | buffer $::audioBuffer"}
}
proc poll {} {
    set result [studio poll]; if {$result ne ""} {set ::status $result}
    syncMidiTransport
    if {[winfo exists .calibration]} {
        lassign [studio calibration_state] ::calProgress state
        if {$state eq "ready" && [.calibration.actions.apply cget -state] eq "disabled"} {
            lassign [studio calibration_report] verified failed excluded rows estimated untested
            set ::calText "$verified verified within ±1 cent; $failed failed; $excluded excluded; $estimated interpolated (not verified); $untested untouched. Full mode is required to verify every note."
            fill $::calTable $rows
            .calibration.actions.cancel configure -state disabled
            .calibration.actions.apply configure -state normal; .calibration.actions.discard configure -state normal
            wm protocol .calibration WM_DELETE_WINDOW {safe calibration_discard; closeCalibration}
        } elseif {$state eq "idle"} {closeCalibration}
        if {$state eq "running"} {set ::calText "Measuring MIDI bank: $::calProgress / 128"}
    }
    catch {set ::midiProgress [studio render_progress]}
    after 200 poll
}
# Load the specialized presentation modules before constructing widgets.
source [file join [file dirname [info script]] editors.tcl]
# Main layout
set head [ttk::frame .head -style Header.TFrame -padding {12 7}]; pack $head -fill x
ttk::label $head.title -text "VibeOrgan Studio" -style Header.TLabel; pack $head.title -side left
ttk::button $head.audio -text "Audio settings" -style Header.TButton -command audioDialog; pack $head.audio -side right
ttk::button $head.midi -text "MIDI input" -style Header.TButton -command midiInputDialog; pack $head.midi -side right
pack configure $head.midi -padx 6
ttk::notebook .tabs; pack .tabs -fill both -expand 1 -padx 12 -pady {2 6}
ttk::notebook::enableTraversal .tabs
foreach {id text} {voice Voices stop Stops organ Organ midi {MIDI Offline}} {ttk::frame .tabs.$id; .tabs add .tabs.$id -text $text}
# Voice
set v .tabs.voice; ttk::frame $v.bar; pack $v.bar -fill x
button $v.bar blank New {if {[confirmReplace voice]} {safe new voice; set ::checkoutVoice ""; invalidate; refreshVoice}}; button $v.bar open Open {openDoc voice .voice.organ}; button $v.bar new Catalogue voiceCatalogue; button $v.bar save Save {saveDoc voice .voice.organ}; button $v.bar send {Add to stop} sendVoice; button $v.bar update {Update library} replaceVoice
button $v.bar json {Edit JSON} {jsonEditor voice all}; pack configure $v.bar.json -side right
ttk::frame $v.preset
pack $v.preset -fill x -padx 4
ttk::label $v.preset.label -text "Pipe preset"
ttk::combobox $v.preset.choice -state readonly -width 26
pack $v.preset.label $v.preset.choice -side left -padx {0 6}
ttk::label $v.preset.help -text "Drag a dial or press Enter in a value field."
pack $v.preset.help -side right -padx 4
initializeVoicePresets $v.preset.choice
sectionTitle $v summary ""
set vbody [ttk::frame $v.body]; pack $vbody -fill both -expand 1
buildVoiceParameters $vbody
ttk::frame $v.edit; pack $v.edit -fill x -padx 4
field $v.edit {MIDI note} voiceNote 5; button $v.edit show Show refreshVoice; bind $v.edit.evoiceNote <Return> {refreshVoice}; button $v.edit analyze {Measure / scope} analyze; button $v.edit tune Tune {safe voice_tune $::voiceNote; invalidate; refreshVoice}
ttk::frame $v.more; pack $v.more -fill x -padx 4; field $v.more {Decay dB/oct} decay 5; button $v.more propagate {Propagate note} propagate; button $v.more tuneall {Tune bank} tuneBank; button $v.more refs References voiceReferences; button $v.more tools {More tools} voiceMore; button $v.more live Waveform scopeDialog
canvas $v.scope -height 80 -background #202020 -highlightthickness 0; pack $v.scope -fill x -padx 4 -pady 3
foreach pane [list $v.scope $v.more $v.edit] {
    pack configure $pane -side bottom -before $v.body
}
# Stop
set s .tabs.stop; ttk::frame $s.bar; pack $s.bar -fill x
button $s.bar new New {if {[confirmReplace stop]} {safe new stop; set ::checkoutVoice ""; set ::checkoutStop ""; invalidate; refreshStop}}; button $s.bar open Open {openDoc stop .stop.json}; button $s.bar save Save {saveDoc stop .stop.json}; button $s.bar send {Add to organ} sendStop; button $s.bar update {Update organ stop} replaceStop
button $s.bar json {Edit JSON} {jsonEditor stop all}; pack configure $s.bar.json -side right
ttk::frame $s.split; pack $s.split -fill both -expand 1
foreach f {left right} {ttk::frame $s.split.$f; pack $s.split.$f -side left -fill both -expand 1}
set sl $s.split.left; set sr $s.split.right
sectionTitle $sl title "Voice library"
set voices [table $sl voices {ID Register Ratio} {40 180 65} 6]
ttk::frame $sl.tools; pack $sl.tools -fill x; button $sl.tools import Import importVoice; button $sl.tools edit {Edit voice} editLibraryVoice
sectionTitle $sl sectionsTitle "Section breaks"
set sections [table $sl sections {Start Gain Ranks} {70 70 70} 4]
ttk::frame $sl.break; pack $sl.break -fill x; field $sl.break {Start MIDI} breakNote 5; button $sl.break add {Add empty break} {stopOp empty_break $::breakNote}; button $sl.break remove Remove {safe remove_section [selectedSection]; invalidate; refreshStop}
sectionTitle $sr title "Ranks in selected section"
set ranks [table $sr ranks {Voice Gain Cents} {65 100 100} 12]
ttk::frame $sr.fields; pack $sr.fields -fill x; field $sr.fields Gain rankGain 7; field $sr.fields Cents rankDetune 7
ttk::frame $sr.tools; pack $sr.tools -fill x; button $sr.tools add {Add rank} {safe add_rank [selectedSection] [voiceId] $::rankGain $::rankDetune; invalidate; refreshStop}; button $sr.tools edit Update {safe rank_edit [selectedSection] [selected $::ranks] $::rankGain $::rankDetune; invalidate; refreshStop}; button $sr.tools remove Remove {safe remove_rank [selectedSection] [selected $::ranks]; invalidate; refreshStop}; button $sr.tools more Tools rankTools
$sr.tools.add configure -style Primary.TButton
bind $ranks <<TreeviewSelect>> {if {[llength [$::ranks selection]]} {lassign [$::ranks item [selected $::ranks] -values] id ::rankGain ::rankDetune}}
bind $sections <<TreeviewSelect>> {refreshRanks}
ttk::frame $sr.quick; pack $sr.quick -fill x
foreach {id label action} {down {-3 dB} -3 up {+3 dB} 3 mute Mute mute reset {Reset rank} 0} {
    button $sr.quick $id $label [list quickRankGain $action]
}
button $sr.quick key {Reset key} {stopOp key_gain [selectedSection] [selected $::ranks] $::selectedNote 0}
pack forget {*}[pack slaves $sl]
set row 0
foreach pane [list $sl.title $sl.voices $sl.tools $sl.sectionsTitle $sl.sections $sl.break] {
    grid $pane -row $row -column 0 -sticky nsew
    incr row
}
grid columnconfigure $sl 0 -weight 1
grid rowconfigure $sl 1 -weight 3 -uniform stopLists
grid rowconfigure $sl 4 -weight 2 -uniform stopLists
foreach pane [list $sr.quick $sr.tools $sr.fields] {
    pack configure $pane -side bottom -before $sr.title
}
# Organ
set o .tabs.organ; ttk::frame $o.bar; pack $o.bar -fill x
button $o.bar blank New {if {[confirmReplace organ]} {safe new organ; set ::checkoutStop ""; invalidate; refreshOrgan}}; button $o.bar new Template newOrganTemplate; button $o.bar open Open {openDoc organ .organ.json}; button $o.bar save Save {saveDoc organ .organ.json}; button $o.bar acoustics Acoustics organTools; button $o.bar couplers Couplers {couplerDialog organ}; button $o.bar compass Compasses {fieldsDialog organ /compasses Compasses}
button $o.bar json {Edit JSON} {jsonEditor organ all}; pack configure $o.bar.json -side right
sectionTitle $o title Registration
set registration [table $o registration {State Stop Division} {60 330 150} 12]
bind $registration <Double-Button-1> {toggleRegistrationAt %x %y}
ttk::frame $o.actions; pack $o.actions -fill x
ttk::label $o.actions.label -text Division; pack $o.actions.label -side left
ttk::combobox $o.actions.division -textvariable division -state readonly -width 12; pack $o.actions.division -side left
bind $o.actions.division <<ComboboxSelected>> {
    releaseMidi; releaseKeys
    if {$::audioReady && $::division in $::audioDivisions} {set ::audioDivision $::division}
    paintKeyboard
}
button $o.actions import {Import stop} importStop; button $o.actions toggle {Toggle stop} toggleRegistration; button $o.actions edit {Edit stop} editStop; button $o.actions assign {Assign division} {safe assign_stop [selected $::registration] $::division; invalidate; refreshOrgan}; button $o.actions remove Remove {safe remove_stop [selected $::registration]; set ::checkoutStop ""; invalidate; refreshOrgan}; button $o.actions wind Wind windDialog
$o.actions.toggle configure -style Primary.TButton
pack configure $o.actions -side bottom -before $o.registration
# MIDI
set m .tabs.midi; ttk::frame $m.bar; pack $m.bar -fill x
button $m.bar load {Load MIDI} midiLoad; button $m.bar open {Open project} {openDoc midi .midi.json}; button $m.bar save {Save project} {saveDoc midi .midi.json}; button $m.bar organ {Use current organ} {if {[tk_messageBox -type yesno -message "Replace MIDI instrument and clear automation and routes?"] eq "yes"} {safe midi_organ; resetMidiKeyboardAudio; refreshMidi; refreshMidiRegistration}}; button $m.bar routes Routes routeDialog; button $m.bar score {Piano roll} pianoEditor
sectionTitle $m info "No MIDI loaded"
canvas $m.roll -background #202020 -highlightthickness 0 -height 270; pack $m.roll -fill both -expand 1 -padx 4 -pady 3
bind $m.roll <Configure> {drawMidiPreview}
ttk::frame $m.actions; pack $m.actions -fill x; button $m.actions settings {Render settings} settingsDialog; button $m.actions play Play toggleMidiPlayback; button $m.actions pause Pause toggleMidiPause; button $m.actions export {Export WAV} exportMidi; button $m.actions cancel Cancel {safe cancel; halt}; button $m.actions reg Registration... midiRegistration; button $m.actions events Events midiEvents; ttk::progressbar $m.progress -variable ::midiProgress -maximum 100; pack $m.progress -fill x -padx 5
$m.actions.pause configure -width 7 -state disabled
$m.actions.export configure -style Primary.TButton
pack configure $m.actions -side bottom -before $m.roll
pack configure $m.progress -side bottom -before $m.actions -pady {2 4}
foreach {workspace initialDb} {voice -6 stop -6 organ -6 midi 0} {
    set ::volumeDb($workspace) $initialDb
    set ::volumeLabel($workspace) "[format %.1f $initialDb] dB"
}
# Shared transport
ttk::separator .transportDivider; pack .transportDivider -fill x -padx 12
set audio [ttk::frame .audio]; pack $audio -fill x -padx 12 -pady {3 4}
button $audio prepare {Prepare audio} prepare; button $audio stop Stop halt
ttk::label $audio.divisionLabel -text Division; pack $audio.divisionLabel -side left -padx {8 4}
ttk::combobox $audio.division -textvariable audioDivision -state readonly -width 9; pack $audio.division -side left
field $audio Threads workers 3; field $audio {A4 (Hz)} a4 5
ttk::combobox $audio.temperament -textvariable temperament -values {Equal {Quarter-comma meantone} {Werckmeister III} Vallotti Pythagorean {Fifth-comma meantone} {Sixth-comma meantone} {Kirnberger III} Kellner {Young II} {Lehman Bach}} -state readonly -width 13; pack $audio.temperament -side left -padx 2
ttk::frame .transport -style Transport.TFrame -padding {6 4}; pack .transport -fill x -padx 12
button .transport play {Play / release} playSelected
.transport.play configure -style TransportPrimary.TButton
ttk::checkbutton .transport.audition -style Transport.TCheckbutton -text Audition -variable ::audition -command {if {!$::audition} {releaseMidi; releaseKeys}}
ttk::checkbutton .transport.dry -style Transport.TCheckbutton -text Dry -variable ::dryPreview -command wetChanged
ttk::button .transport.scope -text Monitor -command scopeDialog
ttk::label .transport.level -style Transport.TLabel -textvariable ::meterText
ttk::label .transport.volumeTitle -style Transport.TLabel -text Volume
ttk::scale .transport.volume -style Transport.Horizontal.TScale -from -80 -to 24
ttk::label .transport.volumeValue -style Transport.TLabel -width 10
ttk::label .transport.wetTitle -style Transport.TLabel -text "Wet/Dry"
ttk::scale .transport.wet -style Transport.Horizontal.TScale -from -80 -to 24 -variable ::wet -command wetSliderChanged
ttk::label .transport.wetValue -style Transport.TLabel -textvariable ::wetLabel -width 10
ttk::button .transport.room -text "Room default" -command resetWet
pack forget .transport.play
grid .transport.play .transport.audition .transport.dry .transport.scope -row 0 -padx 4 -pady 2 -sticky w
grid .transport.level -row 0 -column 4 -columnspan 3 -sticky e
grid .transport.volumeTitle .transport.volume .transport.volumeValue .transport.wetTitle .transport.wet .transport.wetValue .transport.room -row 1 -padx 4 -pady 2 -sticky ew
grid columnconfigure .transport {1 4} -weight 1
canvas .keyboard -height 67 -background $paper -highlightthickness 1 -highlightbackground $rule -highlightcolor $ink -takefocus 1; pack .keyboard -fill x -padx 12
bind .keyboard <Configure> {paintKeyboard}
bind .tabs <<NotebookTabChanged>> {workspaceChanged}
# Computer keyboard audition is enabled while the piano has focus.
foreach {key note} {a 60 w 61 s 62 e 63 d 64 f 65 t 66 g 67 y 68 h 69 u 70 j 71 k 72} {
    bind .keyboard <KeyPress-$key> [list computerKeyDown $note]
    bind .keyboard <KeyRelease-$key> [list dict unset ::computerKeys $note]
}
bind .keyboard <ButtonPress-1> {focus .keyboard}
bind .keyboard <FocusOut> {set ::computerKeys {}}
bind .audio.division <<ComboboxSelected>> keyboardDivisionChanged

ttk::label .status -textvariable status -anchor w -style Status.TLabel; pack .status -fill x -pady {6 0}
# Reserve the shared controls before the notebook takes the remaining height.
foreach pane {.transportDivider .audio .transport .keyboard .status} {
    pack configure $pane -side bottom -after .head
}
wm protocol . WM_DELETE_WINDOW confirmExit
proc bgerror {msg} {set ::status $msg; if {[info exists ::smoke]} {puts stderr $msg; exit 2}}
refreshAll; paintKeyboard; .tabs select .tabs.organ; if {$startupAudioStatus ne ""} {set ::status $startupAudioStatus}; after 200 poll; after 100 monitorPoll; after 10 pollMidiInput
if {[info exists smoke]} {
    wm geometry . 800x600
    after 400 {
        foreach tab {.tabs.voice .tabs.stop .tabs.organ .tabs.midi} {.tabs select $tab; update}
        .tabs select .tabs.voice; update; analyze
        if {[array size ::voiceParameterText] < 20} {error "Missing voice parameter rows"}
        .tabs select .tabs.stop; update
        if {[llength [$::sections children {}]] < 1} {error "Missing sections"}
        .tabs select .tabs.organ; update
        set stopCount [llength [$::registration children {}]]
        if {$::smoke eq "blank"} {
            set presets [.tabs.voice.preset.choice cget -values]
            if {"Principal" ni $presets || "Open Flute" ni $presets} {
                error "Bundled pipe presets are missing"
            }
            if {$stopCount != 0 || [llength [$::voices children {}]] != 0 ||
                [studio json voice register] ne {"New voice"}} {error "Expected fresh startup documents"}
            foreach kind {voice stop organ midi} {
                if {[studio dirty $kind]} {error "Dirty startup document: $kind"}
            }
            puts "Studio started without examples"
            destroy .
            return
        }
        if {$stopCount < 1} {error "Missing organ stops"}
        puts "Native Studio GUI workflow smoke passed at 800x600"
        if {[info exists ::env(VIBEORGAN_EDITOR_SMOKE)]} {source $::env(VIBEORGAN_EDITOR_SMOKE); editorSmoke}
        if {[info exists ::env(VIBEORGAN_STUDIO_TEST_AUDIO)]} {
            audioDialog; update
            set found 0
            foreach row [$::audioTable children {}] {
                lassign [$::audioTable item $row -values] id name api supported
                if {$id>=0 && $supported eq "Yes"} {$::audioTable selection set $row; set found 1; break}
            }
            if {!$found} {error "No compatible test output"}
            set ::audioBuffer 512; applyAudioSettings
            if {[lindex [studio audio_settings] 1]!=512} {error "Buffer not applied"}
             .tabs select .tabs.organ; update; prepare; note 69 1; scopeDialog; update; wetChanged; after 100; updateAudioMonitor; note 69 0; halt; destroy .monitor
            puts "Audio settings dialog and selected stream passed"
        }
        if {[info exists ::env(VIBEORGAN_STUDIO_TEST_CALIBRATION)]} {
            .tabs select .tabs.voice; update; tuneBank; drawMidiPreview; update
            after 100 cancelBank
            after 200 smokeWaitCancellation
        } else {destroy .}
    }
}

# Extended GUI smoke helper: poll cancellation and then exercise a complete bank.
proc smokeWaitCancellation {} {
    if {[winfo exists .calibration]} {after 100 smokeWaitCancellation; return}
    puts "Calibration cancellation dialog passed"
    tuneBank; after 200 smokeWaitCalibration
}
proc smokeWaitCalibration {} {
    if {![winfo exists .calibration]} {error "Calibration failed before review"}
    if {[lindex [studio calibration_state] 1] ne "ready"} {after 200 smokeWaitCalibration; return}
    lassign [studio calibration_report] verified failed excluded rows
    if {[llength $rows]!=128 || $verified+$failed+$excluded!=128 || $failed!=0} {error "Invalid bank report"}
    .calibration.actions.apply invoke
    if {[winfo exists .calibration]} {error "Calibration apply did not close dialog"}
    puts "Calibration completion, report and apply passed"; destroy .
}
