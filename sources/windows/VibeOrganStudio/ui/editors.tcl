# Structured editors. Document mutations and validation are performed in C++.
proc dialog {w title geometry} {
    if {[winfo exists $w]} {destroy $w}
    toplevel $w; wm title $w $title; wm geometry $w $geometry; wm transient $w .
}
proc fieldsDialog {kind path {title "Document settings"}} {
    set rows [safe fields $kind $path]
    dialog .fields $title 670x440
    set ::fieldKind $kind; set ::fieldPath $path; set ::fieldChanges [dict create]
    set ::fieldTable [table .fields data {Parameter Type Value} {315 80 160} 12]
    fill $::fieldTable $rows
    set ::fieldValue ""
    ttk::frame .fields.edit; pack .fields.edit -fill x
    field .fields.edit Value fieldValue 26
    button .fields.edit stage {Set value} stageField
    button .fields.edit apply {Apply changes} applyFields
    button .fields.edit close Cancel {destroy .fields}
    bind $::fieldTable <<TreeviewSelect>> {if {[llength [$::fieldTable selection]]} {set ::fieldValue [lindex [$::fieldTable item [selected $::fieldTable] -values] 2]}}
    ttk::label .fields.tip -text "Set one or more values, then Apply changes. Boolean values: true / false."; pack .fields.tip -fill x
    grab set .fields
}
proc stageField {} {
    set id [selected $::fieldTable]; lassign [$::fieldTable item $id -values] path type old
    dict set ::fieldChanges $path $::fieldValue
    $::fieldTable item $id -values [list $path $type $::fieldValue]
}
proc applyFields {} {
    if {[dict size $::fieldChanges]} {safe fields_apply $::fieldKind {*}$::fieldChanges; invalidate; refreshAll}
    destroy .fields
}
proc askValue {title label default callback} {
    dialog .ask $title 440x135; set ::askValue $default
    ttk::label .ask.label -text $label -wraplength 420; pack .ask.label -fill x -padx 8 -pady 6
    ttk::entry .ask.value -textvariable ::askValue; pack .ask.value -fill x -padx 8
    ttk::frame .ask.buttons; pack .ask.buttons -fill x
    button .ask.buttons apply Apply [list answerValue $callback]; button .ask.buttons cancel Cancel {destroy .ask}
    bind .ask.value <Return> [list answerValue $callback]; grab set .ask; focus .ask.value
}
proc answerValue {callback} {set v $::askValue; {*}$callback $v; if {[winfo exists .ask]} {destroy .ask}}
proc voiceReferences {} {
    set refs [studio voice_refs]; dialog .references "Reference notes" 690x380
    for {set n 0} {$n<128} {incr n} {
        set ::ref($n) [expr {$n in $refs}]; set row [expr {$n/12}]; set col [expr {$n%12}]
        ttk::checkbutton .references.n$n -text $n -variable ::ref($n); grid .references.n$n -row $row -column $col -sticky w
    }
    ttk::button .references.apply -text Apply -command applyReferences; grid .references.apply -row 11 -column 0 -columnspan 6 -sticky ew
    ttk::button .references.cancel -text Cancel -command {destroy .references}; grid .references.cancel -row 11 -column 6 -columnspan 6 -sticky ew
    grab set .references
}
proc applyReferences {} {set refs {}; for {set n 0} {$n<128} {incr n} {if {$::ref($n)} {lappend refs $n}}; safe voice_refs_set {*}$refs; destroy .references}
proc voiceFootage {v} {safe fields_apply voice /frequency_multiplier $v; invalidate; refreshVoice}

# Voice parameters in the order and wording of the Python Studio (studio voice_layout):
# each row has its label and unit, a slider and the exact value. Output level is shown
# and typed in dB; the bank keeps linear values. A slider applies when released.
set ::voiceGainFloor -160
proc voiceValueText {name value} {
    if {$name eq "outputLevel"} {
        if {$value <= 0} {return -inf}
        return [format %.12g [expr {20*log10($value)}]]
    }
    return [format %.12g $value]
}
proc voiceTextValue {name text} {
    set text [string map {, .} [string trim $text]]
    if {$name eq "outputLevel"} {
        if {$text eq "-inf"} {return 0}
        if {![string is double -strict $text]} {error "Enter the output level in dB"}
        if {$text <= $::voiceGainFloor} {return 0}
        return [expr {pow(10, $text/20.)}]
    }
    if {![string is double -strict $text]} {error "Enter a number"}
    return $text
}
proc voiceSliderValue {name value} {
    if {$name eq "outputLevel"} {
        return [expr {$value > 0 ? max($::voiceGainFloor, 20*log10($value)) : $::voiceGainFloor}]
    }
    return $value
}

proc buildVoiceParameters {parent} {
    set box [ttk::labelframe $parent.box -text "Flue pipe parameters" -padding 4]
    pack $box -fill both -expand 1
    set ::voiceParameterBox $box
    ttk::frame $box.type
    ttk::label $box.type.label -text "Pipe termination"
    ttk::combobox $box.type.choice -textvariable ::voiceTermination -values {Open Stopped} \
        -state readonly -width 10
    ttk::button $box.type.all -text "Apply to all" -command applyVoiceTerminationToAll
    pack $box.type.label -side left
    pack $box.type.choice -side left -padx 8
    pack $box.type.all -side left
    bind $box.type.choice <<ComboboxSelected>> selectVoiceTermination
    ttk::label $box.delay -textvariable ::voiceDelayText
    pack $box.type -fill x -pady {2 4}
    pack $box.delay -anchor w -pady {0 3}
    set ::voiceParameterCanvas $box.c
    canvas $box.c -highlightthickness 0 -background $::paper -height 160 -yscrollincrement 12
    ttk::scrollbar $box.scroll -orient vertical -command [list $box.c yview]
    $box.c configure -yscrollcommand [list $box.scroll set]
    pack $box.scroll -side right -fill y
    pack $box.c -side left -fill both -expand 1
    set ::voiceParameterForm [ttk::frame $box.c.form]
    grid columnconfigure $::voiceParameterForm 1 -weight 1
    $box.c create window 0 0 -anchor nw -window $::voiceParameterForm -tags form
    bind $box.c <Configure> [list $box.c itemconfigure form -width %w]
    bind $::voiceParameterForm <Configure> [list resizeVoiceParameters $box.c]
    bindVoiceParameterScroll $box.c
    bindVoiceParameterScroll $::voiceParameterForm
}

proc resizeVoiceParameters {canvas} {
    $canvas configure -scrollregion [$canvas bbox form]
}

proc bindVoiceParameterScroll {widget} {
    bind $widget <MouseWheel> {$::voiceParameterCanvas yview scroll [expr {%D > 0 ? -3 : 3}] units; break}
    bind $widget <Button-4> {$::voiceParameterCanvas yview scroll -3 units; break}
    bind $widget <Button-5> {$::voiceParameterCanvas yview scroll 3 units; break}
}

proc addVoiceParameter {name label lo hi step row} {
    set form $::voiceParameterForm
    if {$name eq "outputLevel"} {
        set lo $::voiceGainFloor
        set hi [expr {20*log10($hi)}]
    }
    set ::voiceParameterBounds($name) [list $lo $hi $step]
    ttk::label $form.label$name -text $label -wraplength 190
    ttk::scale $form.scale$name -from $lo -to $hi -length 140 \
        -variable ::voiceParameterScale($name) -command [list previewVoiceScale $name]
    ttk::entry $form.entry$name -textvariable ::voiceParameterText($name) -width 16
    grid $form.label$name -row $row -column 0 -sticky w -padx {6 12}
    grid $form.scale$name -row $row -column 1 -sticky ew -pady 2
    grid $form.entry$name -row $row -column 2 -padx {8 12}
    bind $form.scale$name <ButtonRelease-1> [list commitVoiceParameter $name]
    foreach key {Left Right Up Down} {
        bind $form.scale$name <KeyRelease-$key> [list commitVoiceParameter $name]
    }
    bind $form.entry$name <Return> [list commitVoiceParameter $name]
    bind $form.entry$name <FocusOut> [list commitVoiceParameter $name]
    bind $form.entry$name <Escape> [list restoreVoiceParameter $name]
    foreach widget [list $form.label$name $form.scale$name $form.entry$name] {
        bindVoiceParameterScroll $widget
    }
}

proc refreshVoiceParameters {note} {
    set values {}
    foreach pair [studio voice_rows $note] {
        lassign $pair name value
        dict set values $name $value
    }
    set kind [string trim [studio json voice type] \"]
    set ::voiceParameterNote $note
    if {![info exists ::voiceParameterKind] || $::voiceParameterKind ne $kind} {
        foreach widget [winfo children $::voiceParameterForm] {destroy $widget}
        array unset ::voiceParameterText
        array unset ::voiceParameterScale
        array unset ::voiceParameterBounds
        set ::voiceParameterKind $kind
        set row 0
        foreach group [studio voice_layout] {
            lassign $group heading rows
            set label [ttk::label $::voiceParameterForm.group$row -text $heading -style Section.TLabel]
            grid $label -row $row -column 0 -columnspan 3 -sticky ew -pady {6 2}
            bindVoiceParameterScroll $label
            foreach entry $rows {
                incr row
                addVoiceParameter {*}$entry $row
            }
            incr row
        }
        addVoiceCharacterRows $row
        $::voiceParameterCanvas yview moveto 0
        $::voiceParameterBox configure -text [expr {$kind eq "flue" ? "Flue pipe parameters" : "Reed pipe parameters"}]
        if {$kind eq "flue"} {
            pack $::voiceParameterBox.type -fill x -pady {2 4} -before $::voiceParameterBox.delay
        } else {
            pack forget $::voiceParameterBox.type
        }
    }
    set ::voiceParameterValues $values
    foreach name [dict keys $values] {
        if {[info exists ::voiceParameterBounds($name)]} {restoreVoiceParameter $name}
    }
    set target [studio voice_target $note]
    if {$kind eq "flue"} {
        set closed [expr {[dict get $values closed] != 0}]
        set ::voiceTermination [expr {$closed ? "Stopped" : "Open"}]
        set ::voiceDelayText [format "Internal delay frequency: %.2f Hz" [expr {$target*($closed ? 2 : 1)}]]
    } else {
        set ::voiceDelayText [format "Target frequency: %.2f Hz" $target]
    }
    refreshVoiceCharacter
}

# Voice-wide pipe character (docs/PIPE_CHARACTER.md): the same for every note.
# Bounds and the field list come from the engine schema through the bridge. The air jet
# fields (docs/jet_drive/04_VOICING.md) are grouped in their own sections.
array set ::voiceCharacterLabels {
    formant_hz {Formant at 139 Hz (Hz, 0 = off)}
    formant_slope {Formant pitch slope}
    formant_gain_db {Formant gain (dB)}
    formant_q {Formant Q}
    wander_depth {Wind wander depth (fraction)}
    wander_rate_hz {Wind wander rate (Hz)}
    wind_sensitivity {Tremulant and wind response}
    wind_pitch_cents {Wind pitch (cents per 1 %)}
    chiff_db {Chiff (attack noise, dB)}
    chiff_periods {Chiff length (periods, 0 = voice)}
    chiff_spread_db {Chiff spread per pipe (dB)}
    fundamental_lock {Fundamental lock (0 = overblow)}
    jet_drive {Jet drive model (0 = original loop)}
    mouth_width {Mouth width (of circumference)}
    cut_up {Cut-up (x voiced jet length)}
    cut_up_slope {Treble cut-up fall (per octave)}
    node_hole {Mid-length hole (0 to 0.5)}
    jet_height {Jet thickness (h / cut-up)}
    speaking_mode {Speaking mode (1 = fundamental)}
    labium_offset {Labium offset (y0 / h)}
    jet_convection {Convection speed (cp / Uj)}
    jet_growth {Jet growth (alpha_i h)}
    jet_growth_slope {Jet growth rise in the bass (per octave)}
    foot_pressure_rise {Foot pressure rise (ms)}
    mouth_loss {Mouth loss (1 / alpha_vc^2)}
    turbulence {Jet turbulence (0 to 1)}
    mouth_tone_periods {Mouth tone length (periods, 0 = off)}
    mouth_tone_db {Mouth tone strength at C4 (dB)}
    mouth_tone_slope {Mouth tone slope (dB per octave)}
    mouth_tone_bass {Mouth tone rise in the bass (dB)}
    chiff_bass {Chiff rise in the bass (dB per octave)}
}
set ::voiceCharacterSections {
    {Pipe character (whole voice)} {formant_hz formant_slope formant_gain_db formant_q
        wander_depth wander_rate_hz wind_sensitivity wind_pitch_cents chiff_db chiff_periods
        chiff_spread_db chiff_bass fundamental_lock}
    {Air jet (jet drive, whole voice)} {jet_drive mouth_width cut_up cut_up_slope jet_height
        speaking_mode node_hole mouth_tone_periods mouth_tone_db mouth_tone_slope
        mouth_tone_bass}
    {Air jet, advanced} {labium_offset jet_convection jet_growth jet_growth_slope
        foot_pressure_rise mouth_loss turbulence}
}
# Whole-number fields: the slider moves in steps of one.
set ::voiceCharacterIntegers {jet_drive speaking_mode}
set jetOnly { Acts only when the jet drive model is on.}
array set ::voiceCharacterTips [list \
    fundamental_lock {Original flue loop only: 1 keeps the fundamental peak of the loop filter, 0 lets the pipe overblow. The jet drive model selects its regime from the jet instead.} \
    jet_drive {Physical air-jet model: the jet crossing the mouth, deflected by the sound of the pipe, drives the resonator, so the speech, the competition of the pipe's resonances and the response to the wind come from the physics. 0 keeps the original flue loop; the air jet fields act only when it is 1.} \
    mouth_width "Mouth width divided by the pipe circumference. Principals about 1/4 (0.25), flutes 2/9 (0.22), strings 1/5 (0.2), wooden stopped pipes up to 0.3. A narrower mouth couples the jet more strongly to the pipe and radiates less flow.$jetOnly" \
    cut_up "Mouth height (flue to upper lip) relative to the jet length voiced note by note (Jet ratio). A higher cut-up lengthens the jet's travel: rounder, more fundamental, slower speech (flutes 0.85). A low cut-up gives a keener tone that overblows more easily (strings 0.5).$jetOnly" \
    cut_up_slope "Voicers cut the treble lower, so that the jet keeps up with the losses of small pipes. Above C4 the cut-up is multiplied by (f / 261.6 Hz) to the power -slope: 0.1 lowers it by 7 % per octave. Below C4 the cut-up is unchanged.$jetOnly" \
    jet_height "Flue (windway) thickness relative to the cut-up, typically 0.15 to 0.5. A relatively thick jet follows only slow deflections, which steadies narrow pipes (strings 0.7); a thin jet amplifies more and speaks faster.$jetOnly" \
    node_hole "A small hole bored half way up a double-length pipe (harmonic flutes). It drains the resonances with a pressure maximum there (the fundamental and the odd ones) and leaves the even ones: 0.5 suppresses the odd resonances, so the pipe speaks its octave. Use it with speaking mode 2.$jetOnly" \
    speaking_mode "Resonance the pipe is voiced to speak on. 2 is the overblown treble of a harmonic flute: a double-length pipe sounding its octave, tuned on that regime (the note frequency is that of the long pipe). 1 for every other pipe.$jetOnly" \
    labium_offset "Offset of the upper lip from the jet axis, in jet thicknesses. 0 centres the jet (odd partials, the steadiest speech); 0.1 to 0.3 adds even partials but slows the attack.$jetOnly" \
    jet_convection "Speed of the disturbances along the jet relative to the jet speed: 0.3 to 0.6 in measurements. It sets the delay of the jet across the mouth, and so which resonance the jet favours: lower values push the pipe towards higher regimes.$jetOnly" \
    jet_growth "Spatial growth rate of the jet's sinuous instability times its thickness, about 0.3 to 0.5. More growth means more gain: a faster speech, and a pipe more ready to overblow.$jetOnly" \
    jet_growth_slope "Growth of the jet along the compass: below C4 it is multiplied by (261.6 Hz / f) to the power slope, up to a growth of 1. 0 keeps the same growth, and the bass then takes as many periods as the treble, so it is slow. 0.2 to 0.5 gives low pipes the speed of recorded ones; low principals need the least: above a growth of about 0.5 some leave their fundamental when the wind falls.$jetOnly" \
    foot_pressure_rise "Time constant of the pipe foot filling through the toe hole when the pallet opens: a few ms with an open toe, tens of ms with a closed-in toe (gentler, slower speech). The release follows the voice's wind envelope (Wind release).$jetOnly" \
    mouth_loss "Nonlinear loss of the flow through the mouth (vena contracta), 1 / alpha_vc^2 with the discharge coefficient alpha_vc: about 0.6 for sharp edges (2.8), towards 1 for rounded ones. It limits the amplitude and softens the tone.$jetOnly" \
    turbulence "Random fluctuation of the jet, heard only through the jet and the pipe. It can seed the oscillation and colours the attack, but adds no noise to the output.$jetOnly" \
    mouth_tone_periods "Chiff made by the jet itself: at the start of the note the flow at the upper lip pushes the jet back at the flue, and the jet whistles near the fifth partial until the pipe takes over. The length is in periods of the note, so a low pipe whistles longer than a high one: 20 periods sound for about 107 ms at C4, 27 ms at C6. 0 turns it off. The held note does not change.$jetOnly" \
    mouth_tone_db "Drive of the mouth tone, at C4. How loud the whistle comes out depends on the pipe; too strong a drive can delay the speech or throw the pipe into another regime. The examples aim at 20 dB below the held fundamental for Classical voices and 34 dB for Romantic ones.$jetOnly" \
    mouth_tone_slope "Change of the mouth tone strength per octave above C4. Bass pipes whistle more easily, so the examples use positive slopes (weaker in the bass).$jetOnly" \
    mouth_tone_bass "Extra strength of the mouth tone in the bass: full from C3 down, a third of it at C4, none from C5 up. Low pipes of real organs whistle and hiss clearly, about 20 dB below the held note. Raise it until the chiff is heard, then try the note at a lower wind: too much delays the speech of narrow pipes.$jetOnly" \
    chiff_bass "Rise of the attack noise below C4, in dB per octave. The breath of the attack is broader than the whistle of the mouth tone and blends with it. The steady breath noise does not change." \
]
unset jetOnly

# Monochrome hover help, shown after a short delay and kept on screen.
proc tooltip {widget text} {
    bind $widget <Enter> +[list tooltipSchedule $widget $text]
    bind $widget <Leave> +[list tooltipHide]
    bind $widget <ButtonPress> +[list tooltipHide]
}
proc tooltipSchedule {widget text} {
    tooltipHide
    set ::tooltipJob [after 600 [list tooltipShow $widget $text]]
}
proc tooltipShow {widget text} {
    unset -nocomplain ::tooltipJob
    if {![winfo exists $widget] || ![winfo viewable $widget]} {return}
    set w .tooltip
    catch {destroy $w}
    toplevel $w -background $::ink
    wm overrideredirect $w 1
    catch {wm attributes $w -topmost 1}
    label $w.text -text $text -justify left -wraplength 300 -background $::surface \
        -foreground $::ink -padx 6 -pady 4 -font TkTooltipFont
    pack $w.text -padx 1 -pady 1
    update idletasks
    set width [winfo reqwidth $w]
    set height [winfo reqheight $w]
    set x [expr {min([winfo rootx $widget] + 12, [winfo screenwidth $widget] - $width - 4)}]
    set y [expr {[winfo rooty $widget] + [winfo height $widget] + 4}]
    if {$y + $height > [winfo screenheight $widget]} {
        set y [expr {[winfo rooty $widget] - $height - 4}]
    }
    wm geometry $w +[expr {max(0, $x)}]+$y
}
proc tooltipHide {} {
    if {[info exists ::tooltipJob]} {after cancel $::tooltipJob; unset ::tooltipJob}
    catch {destroy .tooltip}
}

proc addVoiceCharacterRows {row} {
    set form $::voiceParameterForm
    array unset ::voiceCharacterText
    array unset ::voiceCharacterScale
    # Fields that apply to this pipe type (reeds have no air jet), in schema order.
    set fields {}
    foreach entry [studio voice_character] {
        lassign $entry name value lo hi
        dict set fields $name [list $lo $hi]
    }
    set section 0
    foreach {heading names} $::voiceCharacterSections {
        set shown {}
        foreach name $names {
            if {[dict exists $fields $name]} {lappend shown $name}
        }
        if {![llength $shown]} {continue}
        set label [ttk::label $form.characterHeading$section -text $heading -style Section.TLabel]
        grid $label -row $row -column 0 -columnspan 3 -sticky ew
        bindVoiceParameterScroll $label
        incr section
        foreach name $shown {
            lassign [dict get $fields $name] lo hi
            incr row
            set key character$name
            ttk::label $form.label$key -text $::voiceCharacterLabels($name) -wraplength 190
            ttk::scale $form.scale$key -from $lo -to $hi -length 110 \
                -variable ::voiceCharacterScale($name) \
                -command [list previewVoiceCharacter $name]
            bind $form.scale$key <ButtonRelease-1> [list commitVoiceCharacterScale $name]
            ttk::entry $form.entry$key -textvariable ::voiceCharacterText($name) -width 18
            bind $form.entry$key <Return> [list commitVoiceCharacter $name]
            bind $form.entry$key <Escape> refreshVoiceCharacter
            grid $form.label$key -row $row -column 0 -sticky w -padx 6
            grid $form.scale$key -row $row -column 1
            grid $form.entry$key -row $row -column 2 -padx {8 12}
            foreach widget [list $form.label$key $form.scale$key $form.entry$key] {
                bindVoiceParameterScroll $widget
                if {[info exists ::voiceCharacterTips($name)]} {
                    tooltip $widget $::voiceCharacterTips($name)
                }
            }
        }
        incr row
    }
    set buttons [ttk::frame $form.characterButtons]
    ttk::button $buttons.factory -text {Loaded character}         -command {voiceCharacterReset factory}
    ttk::button $buttons.none -text {No character} -command {voiceCharacterReset none}
    pack $buttons.factory $buttons.none -side left -padx {0 6}
    grid $buttons -row $row -column 0 -columnspan 3 -sticky w -padx 6 -pady {4 8}
}

proc refreshVoiceCharacter {} {
    foreach entry [studio voice_character] {
        lassign $entry name value
        set ::voiceCharacterText($name) $value
        set ::voiceCharacterScale($name) $value
    }
}

proc previewVoiceCharacter {name value} {
    if {$name in $::voiceCharacterIntegers} {
        set value [expr {round($value)}]
        set ::voiceCharacterScale($name) $value
    }
    set ::voiceCharacterText($name) [format %.6g $value]
}

proc commitVoiceCharacterScale {name} {
    set value $::voiceCharacterScale($name)
    if {$name in $::voiceCharacterIntegers} {set value [expr {round($value)}]}
    set ::voiceCharacterText($name) [format %.6g $value]
    commitVoiceCharacter $name
}

proc commitVoiceCharacter {name} {
    set text [string trim $::voiceCharacterText($name)]
    if {[catch {safe voice_character_set $name $text}]} {
        refreshVoiceCharacter
        return
    }
    invalidate
    refreshVoiceCharacter
}

proc voiceCharacterReset {mode} {
    if {[catch {safe voice_character_reset $mode}]} {return}
    invalidate
    refreshVoiceCharacter
}

proc restoreVoiceParameter {name} {
    set value [dict get $::voiceParameterValues $name]
    set ::voiceParameterText($name) [voiceValueText $name $value]
    set ::voiceParameterScale($name) [voiceSliderValue $name $value]
}

proc previewVoiceScale {name value} {
    lassign $::voiceParameterBounds($name) lo hi step
    set value [expr {min($hi, max($lo, $lo + round(($value - $lo) / $step) * $step))}]
    if {$name eq "outputLevel" && $value <= $::voiceGainFloor} {
        set ::voiceParameterText($name) -inf
    } else {
        set ::voiceParameterText($name) [format %.12g $value]
    }
}

# Apply one edit to the displayed note. A sounding note is restarted with the new
# values, so the change is heard as in the Python Studio.
proc commitVoiceParameter {name} {
    if {![info exists ::voiceParameterValues] || ![dict exists $::voiceParameterValues $name]} {return}
    if {$::voiceNote ne $::voiceParameterNote} {
        restoreVoiceParameter $name
        return
    }
    set text [string trim $::voiceParameterText($name)]
    if {$text eq [voiceValueText $name [dict get $::voiceParameterValues $name]]} {
        restoreVoiceParameter $name
        return
    }
    if {[catch {voiceTextValue $name $text} value]} {
        set ::status $value
        restoreVoiceParameter $name
        return
    }
    if {[catch {safe voice_edit $::voiceParameterNote $name $value}]} {
        restoreVoiceParameter $name
        return
    }
    voiceEdited
}

proc voiceEdited {} {
    set sounding [expr {[currentWorkspace] eq "voice" && $::voiceNote in $::pressed}]
    invalidate
    refreshVoice
    if {$sounding} {note $::voiceNote 1}
}

proc selectVoiceTermination {} {
    set closed [expr {$::voiceTermination eq "Stopped" ? 1 : 0}]
    if {[catch {safe voice_edit $::voiceNote closed $closed}]} {refreshVoice; return}
    voiceEdited
}

proc applyVoiceTerminationToAll {} {
    if {[tk_messageBox -type yesno -icon question -title "Pipe termination" \
            -message "Apply this termination to all 128 notes? Retuning is recommended."] ne "yes"} {return}
    safe voice_termination $::voiceNote
    voiceEdited
}

proc applyVoiceFootage {args} {
    set text [string trim $::voiceFootage]
    set value ""
    foreach row [studio voice_footages] {
        if {[lindex $row 0] eq $text} {set value [lindex $row 1]}
    }
    if {$value eq ""} {
        set number [string map {, .} $text]
        if {[regexp {^([0-9]+)/([0-9]+)$} $number -> a b] && $b != 0} {
            set value [expr {double($a)/$b}]
        } elseif {[string is double -strict $number]} {
            set value $number
        } else {
            tk_messageBox -icon error -title "Frequency multiplier" \
                -message "Enter a footage, fraction or number between 1/4 and 64."
            refreshVoice
            return
        }
    }
    if {$value == [fieldLookup voice /frequency_multiplier]} {return}
    if {[catch {safe fields_apply voice /frequency_multiplier $value}]} {refreshVoice; return}
    voiceEdited
    set ::status "Multiplier changed \u2014 retuning recommended"
}

proc refreshVoiceHeader {} {
    set ratio [fieldLookup voice /frequency_multiplier]
    set ::voiceFootage [format %g $ratio]
    foreach row [studio voice_footages] {
        if {[lindex $row 1] == $ratio} {set ::voiceFootage [lindex $row 0]}
    }
    set ::voiceRange [studio voice_range]
    set ::voiceTargetText [studio voice_target_text $::voiceNote]
    set ::voicePipeDetails "[studio voice_name]\n\n[studio voice_diagnostics $::voiceNote]"
    set ::voiceRoomText [fieldLookup organ /name]
    if {![catch {fieldLookup organ /acoustics/preset} preset] && $preset ne ""} {append ::voiceRoomText " \u2014 $preset"}
}

proc toggleVoicePlay {} {
    if {$::voiceNote in $::pressed} {
        note $::voiceNote 0
    } else {
        set ::audition 1
        note $::voiceNote 1
    }
}

proc syncVoicePlayButton {} {
    if {![winfo exists .tabs.voice.controls.play]} {return}
    .tabs.voice.controls.play configure \
        -text [expr {$::voiceNote in $::pressed ? "\u25A0 Stop" : "\u25B6 Play"}]
}

proc voiceTuneNote {} {
    halt
    safe voice_tune $::voiceNote
    refreshVoice
}

proc voicePropagate {} {
    set level [voiceValueText outputLevel [dict get $::voiceParameterValues outputLevel]]
    askValue "Propagate to all notes" \
        "Copy MIDI $::voiceNote to all 128 notes (bore scaling follows the pitch). Reference output level: $level dB.\nVolume decay in dB/octave, positive toward higher notes:" \
        0 voicePropagateApply
}

proc voicePropagateApply {decay} {
    if {[tk_messageBox -type yesno -icon warning -title "Propagate" \
            -message "Overwrite all 128 notes? Individual tuning offsets will be lost; retune afterwards."] ne "yes"} {return}
    safe voice_propagate $::voiceNote $decay
    voiceEdited
}

# Model and Register, as in the Python Studio: the register list shows the factory voices
# of the selected model, and a change of model loads the last register used with it.
proc initializeVoicePresets {combo} {
    set folder [file join [file dirname [info script]] factory-voices]
    if {![file isdirectory $folder]} {
        set folder [lindex [initialDirectory voices] 1]
    }
    set ::voicePresetRows {}
    if {$folder ne "" && ![catch {studio voice_catalogue $folder} rows]} {
        set ::voicePresetRows [lsort -dictionary -index 1 $rows]
    }
    set ::voiceRegisterRows {}
    array unset ::voiceLastRegister
    if {![llength $::voicePresetRows]} {
        $combo configure -state disabled
        .tabs.voice.preset.model configure -state disabled
    }
    bind $combo <<ComboboxSelected>> [list chooseVoicePreset $combo]
}

proc showVoiceRegisters {combo kind} {
    set ::voiceRegisterRows {}
    foreach row $::voicePresetRows {
        if {[lindex $row 0] eq $kind} {lappend ::voiceRegisterRows $row}
    }
    $combo configure -values [lmap row $::voiceRegisterRows {lindex $row 1}]
}

proc refreshVoicePreset {combo} {
    set kind [fieldLookup voice /type]
    set register [fieldLookup voice /register]
    set ratio [fieldLookup voice /frequency_multiplier]
    set ::voiceModel [string totitle $kind]
    showVoiceRegisters $combo $kind
    set index 0
    foreach row $::voiceRegisterRows {
        lassign $row presetKind presetRegister presetRatio path
        if {$register eq $presetRegister && $ratio == $presetRatio} {
            $combo current $index
            set ::voiceLastRegister($kind) $path
            return
        }
        incr index
    }
    $combo set ""
}

proc chooseVoiceModel {combo} {
    set kind [string tolower $::voiceModel]
    if {$kind eq [fieldLookup voice /type]} {return}
    if {[info exists ::voiceLastRegister($kind)]} {
        set path $::voiceLastRegister($kind)
    } else {
        set path ""
        foreach row $::voicePresetRows {
            if {[lindex $row 0] eq $kind} {set path [lindex $row 3]; break}
        }
    }
    if {$path eq "" || ![confirmReplace voice]} {refreshVoicePreset $combo; return}
    safe new voice $path
    set ::checkoutVoice ""
    invalidate
    refreshVoice
}

proc chooseVoicePreset {combo} {
    set index [$combo current]
    if {$index < 0} {return}
    set path [lindex $::voiceRegisterRows $index 3]
    if {![confirmReplace voice]} {refreshVoicePreset $combo; return}
    safe new voice $path
    set ::checkoutVoice ""
    invalidate
    refreshVoice
}

proc voiceMore {} {
    dialog .voiceMore "Voice tools" 420x150
    foreach {id label cmd} {
        metadata {Register name} {fieldsDialog voice /register {Register name}}
        footage {Frequency multiplier (exact value)} footageDialog
    } {ttk::button .voiceMore.$id -text $label -command $cmd; pack .voiceMore.$id -fill x -padx 5 -pady 2}
}
proc quickRankGain {action} {
    stopOp quick_rank_gain [selectedSection] [selected $::ranks] $action
}
proc rankTools {} {
    dialog .rankTools "Stop / rank tools" 610x365
    set ::keyMidi $::voiceNote; set ::keyDb 0; set ::decayDb 6; set ::decaySpan 12; set ::spacing 4
    ttk::frame .rankTools.note; pack .rankTools.note -fill x; field .rankTools.note MIDI keyMidi 5; field .rankTools.note {Gain dB} keyDb 9
    button .rankTools.note read Read {set ::keyDb [safe stop_key_gain [selectedSection] [selected $::ranks] $::keyMidi]}
    button .rankTools.note set Apply {stopOp key_gain [selectedSection] [selected $::ranks] $::keyMidi $::keyDb}
    button .rankTools.note reset Reset {stopOp key_gain [selectedSection] [selected $::ranks] $::keyMidi 0}
    ttk::frame .rankTools.decay; pack .rankTools.decay -fill x; field .rankTools.decay {Decay dB/oct} decayDb 6
    ttk::combobox .rankTools.decay.span -textvariable ::decaySpan -values {6 12} -state readonly -width 5; pack .rankTools.decay.span -side left
    button .rankTools.decay apply {Apply decay} {stopOp decay [selectedSection] [selected $::ranks] $::keyMidi $::decayDb $::decaySpan}
    ttk::frame .rankTools.spread; pack .rankTools.spread -fill x; field .rankTools.spread {Spacing cents} spacing 7; button .rankTools.spread apply {Spread unisons} {stopOp spread [selectedSection] [selected $::ranks] $::spacing}
    ttk::frame .rankTools.order; pack .rankTools.order -fill x; button .rankTools.order up {Move rank up} {set i [selected $::ranks]; stopOp move [selectedSection] $i -1; $::ranks selection set [expr {$i-1}]}; button .rankTools.order down {Move rank down} {set i [selected $::ranks]; stopOp move [selectedSection] $i 1; $::ranks selection set [expr {$i+1}]}
    button .rankTools.order remove {Remove unused voice} {stopOp remove_voice [voiceId]; set ::checkoutVoice ""}
    ttk::frame .rankTools.breaks; pack .rankTools.breaks -fill x; button .rankTools.breaks clear {Clear section} {if {[tk_messageBox -type yesno -message "Clear all ranks in this section?"] eq "yes"} {stopOp clear [selectedSection]}}; button .rankTools.breaks undo {Undo removed break} {stopOp undo_break 0}
    ttk::frame .rankTools.gain; pack .rankTools.gain -fill x; button .rankTools.gain master {Master gain dB} {askValue "Master gain" "Gain in dB (-160 = mute)" 0 {stopOp master_gain 0}}; button .rankTools.gain section {Section gain dB} {askValue "Section gain" "Gain in dB (-160 = mute)" 0 [list stopOp section_gain [selectedSection]]}
    button .rankTools.gain name {Stop name} {fieldsDialog stop /name {Stop name}}
    ttk::frame .rankTools.more; pack .rankTools.more -fill x
    button .rankTools.more rank {Rank gain dB} {askValue "Rank gain" "Gain in dB (-160 = mute)" 0 [list stopOp rank_gain [selectedSection] [selected $::ranks]]}
    button .rankTools.more mapping {Sounding ranks} mappingDialog
    button .rankTools.more division {Stop division} {fieldsDialog stop /division_id {Stop division}}
    ttk::label .rankTools.tip -text "Select a rank or section in the Stops tab before applying a tool. Decay spans 6 or 12 semitones." -wraplength 590; pack .rankTools.tip -fill x -padx 6
}
proc couplerDialog {{kind organ}} {
    set rows [safe coupler_rows $kind]; dialog .couplers "Unison couplers" 440x440
    set ::couplerKind $kind; set ::couplerRows $rows; set i 0
    foreach row $rows {lassign $row a b on; set ::coupler($i) $on; ttk::checkbutton .couplers.c$i -text "$a plays $b" -variable ::coupler($i); pack .couplers.c$i -anchor w; incr i}
    ttk::button .couplers.apply -text Apply -command applyCouplers; pack .couplers.apply; grab set .couplers
}
proc applyCouplers {} {
    set pairs {}; set i 0; foreach row $::couplerRows {if {$::coupler($i)} {lappend pairs {*}[lrange $row 0 1]}; incr i}
    if {$::couplerKind eq "organ"} {safe organ_operation couplers {*}$pairs; invalidate; refreshOrgan} else {safe midi_edit couplers {*}$pairs; resetMidiKeyboardAudio}
    destroy .couplers
}
proc organOp {op args} {safe organ_operation $op {*}$args; invalidate; refreshOrgan}
proc loadRoomPreset {} {set p [tk_getOpenFile {*}[initialDirectory presets reverb] -filetypes {{{Room presets} *.organ.json}}]; if {$p ne ""} {organOp preset $p}}
proc zoneDialog {} {
    dialog .zones "Acoustic zones" 650x460
    set ::zoneTable [table .zones list {Zone X Y Z Layout} {170 75 75 75 140} 6]
    fill $::zoneTable [zoneRows]
    canvas .zones.map -height 160 -background #242424; pack .zones.map -fill both -expand 1 -padx 4
    ttk::frame .zones.buttons; pack .zones.buttons -fill x
    button .zones.buttons edit {Zone settings} {fieldsDialog organ /acoustics/zones/[selected $::zoneTable] {Zone settings}}
    button .zones.buttons custom {Custom positions} {set i [selected $::zoneTable]; organOp custom_positions $i; fieldsDialog organ /acoustics/zones/$i/pipe_positions {Individual pipe positions}}
    button .zones.buttons refresh Refresh refreshZones
    bind .zones.map <Configure> {drawZones}; bind .zones.map <Button-1> {moveZone %x %y}
    drawZones
}
proc fieldLookup {kind path} {return [lindex [lindex [studio fields $kind $path] 0] 2]}
# The bridge returns flat JSON-pointer rows. Keep document order because
# the selected table row identifies the zone index used by fields_apply.
proc zoneRows {} {
    set zones [dict create]
    foreach field [studio fields organ /acoustics/zones] {
        lassign $field path type value
        set parts [split $path /]
        if {[llength $parts] == 5} {
            dict set zones [lindex $parts 3] [lindex $parts 4] $value
        }
    }

    set rows {}
    dict for {index zone} $zones {
        set layout Centered
        if {[dict exists $zone pipe_layout]} {
            set layout [dict get $zone pipe_layout]
        }
        lappend rows [list [dict get $zone id] [dict get $zone x] \
            [dict get $zone y] [dict get $zone z] $layout]
    }
    return $rows
}

proc refreshZones {} {
    fill $::zoneTable [zoneRows]
    drawZones
}

# Share the drawable area between drawing and click-to-position conversion.
# Room dimensions and zone coordinates are in metres. Mic coordinates are fractions.
proc zoneMapGeometry {canvas} {
    set margin 10
    set width [expr {max(1, [winfo width $canvas] - 2 * $margin)}]
    set height [expr {max(1, [winfo height $canvas] - 2 * $margin)}]
    set roomWidth [fieldLookup organ /acoustics/room/width]
    set roomDepth [fieldLookup organ /acoustics/room/depth]
    return [list $margin $width $height $roomWidth $roomDepth]
}

proc drawZones {} {
    set canvas .zones.map
    if {![winfo exists $canvas]} {
        return
    }

    $canvas delete all
    lassign [zoneMapGeometry $canvas] margin width height roomWidth roomDepth
    $canvas create rectangle $margin $margin [expr {$width + $margin}] \
        [expr {$height + $margin}] -outline white
    foreach row [zoneRows] {
        lassign $row name x y
        set x [expr {$margin + $x / $roomWidth * $width}]
        set y [expr {$margin + $y / $roomDepth * $height}]
        $canvas create oval [expr {$x - 4}] [expr {$y - 4}] \
            [expr {$x + 4}] [expr {$y + 4}] -fill #a6a6a6 -outline {}
        $canvas create text $x [expr {$y + 11}] -text $name -fill white
    }
    set micX [fieldLookup organ /acoustics/room/mx]
    set micY [fieldLookup organ /acoustics/room/my]
    $canvas create text [expr {$margin + $micX * $width}] \
        [expr {$margin + $micY * $height}] -text Mic -fill #f5f5f5
}

proc moveZone {x y} {
    if {![llength [$::zoneTable selection]]} {
        return
    }

    set index [selected $::zoneTable]
    lassign [zoneMapGeometry .zones.map] margin width height roomWidth roomDepth
    set x [expr {($x - $margin) / double($width) * $roomWidth}]
    set y [expr {($y - $margin) / double($height) * $roomDepth}]
    # Keep the source at least five centimetres from the acoustic boundary.
    set x [expr {max(.05, min($roomWidth - .05, $x))}]
    set y [expr {max(.05, min($roomDepth - .05, $y))}]
    safe fields_apply organ /acoustics/zones/$index/x $x /acoustics/zones/$index/y $y
    invalidate
    refreshZones
}

proc windDialog {} {safe wind_init; dialog .wind "Wind supply" 480x210; ttk::button .wind.settings -text {Reservoir and division settings} -command {fieldsDialog organ /wind_supply {Wind supply}}; pack .wind.settings -fill x; ttk::button .wind.add -text {Add independent reservoir} -command {organOp reservoir_add}; pack .wind.add -fill x; ttk::button .wind.bellows -text {Physical bellows on/off} -command {organOp bellows_toggle}; pack .wind.bellows -fill x; ttk::label .wind.tip -text "Assign reservoir indices to divisions and set pressure, capacity, droop and recovery. Physical bellows add the bellows, wind trunk and windchest geometry of each reservoir." -wraplength 450; pack .wind.tip}
proc organTools {} {
    dialog .organTools "Organ and acoustics" 510x350
    foreach {id label cmd} {
        room {Room, microphones, 8-band decay and absorption} {fieldsDialog organ /acoustics/room {Room settings}}
        late {Late reverberation} lateEngineDialog
        preset {Load room preset} loadRoomPreset
        zones {Zone placement / pipe stereo} zoneDialog
        stereo {Global stereo width} {fieldsDialog organ /acoustics/stereo_width {Stereo width}}
        add {Add division (C / C-sharp zones)} {askValue "Add division" "Division identifier" solo {organOp add_division}}
        remove {Remove selected division} {if {[tk_messageBox -type yesno -message "Remove $::division?"] eq "yes"} {organOp remove_division $::division}}
        gain {Organ master gain (dB)} {askValue "Master gain" "Gain in dB" 0 {organOp gain}}
        name {Organ name} {fieldsDialog organ /name {Organ name}}
    } {ttk::button .organTools.$id -text $label -command $cmd; pack .organTools.$id -fill x -padx 5 -pady 2}
}
# Late reverberation: one or two coupled volumes, direct level and air. Each continuous
# value has a slider and a synchronised entry.
array set ::lateNetworkNames {single {Single volume (one FDN)} coupled {Coupled volumes (two FDNs)}}
proc lateEngineDialog {} {
    dialog .late "Late reverberation" 600x400
    set f [ttk::frame .late.form -padding 8]; pack $f -fill both -expand 1
    buildLateEngine $f
    ttk::frame .late.buttons; pack .late.buttons -fill x -padx 8 -pady 4
    button .late.buttons apply {Apply} {if {[applyLateEngine]} {destroy .late}}
    button .late.buttons close Cancel {destroy .late}
    grab set .late
}
proc buildLateEngine {f} {
    set ::lateForm $f
    foreach row [studio room_options] {
        lassign $row name value lo hi
        set ::lateOption($name) $value
        set ::lateBounds($name) [list $lo $hi]
    }
    set ::lateNetwork $::lateNetworkNames($::lateOption(late_network))
    ttk::label $f.networkLabel -text {Volumes}
    ttk::combobox $f.network -textvariable ::lateNetwork -state readonly -width 30 \
        -values [list $::lateNetworkNames(single) $::lateNetworkNames(coupled)]
    bind $f.network <<ComboboxSelected>> lateNetworkChanged
    grid $f.networkLabel -row 1 -column 0 -sticky w; grid $f.network -row 1 -column 1 -sticky w -pady 2
    set direct $::lateOption(direct_gain)
    set ::lateOption(direct_gain) [expr {$direct > 0 ? 20 * log10($direct) : -80}]
    set ::lateBounds(direct_gain) {-24 12}
    set row 1
    foreach {name label} {
        coupled_decay_ratio {Decay of the second volume (× the first)}
        coupled_level_db {Level of the second volume (dB)} direct_gain {Direct level (dB)}
        air_temperature {Air temperature (°C)} air_humidity {Relative humidity (%)}
    } {lateSlider $f [incr row] $name $label}
    lateNetworkChanged
    ttk::label $f.tip -wraplength 560 -text "A single volume decays evenly. Coupled volumes (nave with choir, transepts or galleries) start with a faster decay and end with the slower, weaker one of the volumes behind the arches. Both modes keep the RT60 bands of the room as T30, and the same late energy. Wet at 100 % removes the direct sound."
    grid $f.tip -row [incr row] -column 0 -columnspan 3 -sticky w -pady 6
}
proc lateSlider {f row name label} {
    lassign $::lateBounds($name) lo hi
    set ::lateScale($name) [expr {max($lo, min($hi, $::lateOption($name)))}]
    set ::lateText($name) [lateFormat $name $::lateOption($name)]
    ttk::label $f.l$name -text $label
    ttk::scale $f.s$name -from $lo -to $hi -length 260 -variable ::lateScale($name)         -command [list lateScaleMoved $name]
    ttk::entry $f.e$name -textvariable ::lateText($name) -width 9
    bind $f.e$name <Return> [list lateTextEntered $name]
    bind $f.e$name <FocusOut> [list lateTextEntered $name]
    grid $f.l$name -row $row -column 0 -sticky w
    grid $f.s$name -row $row -column 1 -sticky ew -padx 6 -pady 2
    grid $f.e$name -row $row -column 2 -sticky w
}
proc lateFormat {name value} {
    return [format %.3g $value]
}
proc lateScaleMoved {name value} {set ::lateText($name) [lateFormat $name $value]}
proc lateTextEntered {name} {
    lassign $::lateBounds($name) lo hi
    if {![string is double -strict $::lateText($name)]} {set ::lateText($name) [lateFormat $name $::lateScale($name)]; return}
    set value [expr {max($lo, min($hi, $::lateText($name)))}]
    set ::lateScale($name) $value
    set ::lateText($name) [lateFormat $name $value]
}
proc lateNetworkKey {} {return [expr {$::lateNetwork eq $::lateNetworkNames(single) ? "single" : "coupled"}]}
proc lateNetworkChanged {} {
    set state [expr {[lateNetworkKey] eq "single" ? "disabled" : "!disabled"}]
    foreach name {coupled_decay_ratio coupled_level_db} {
        $::lateForm.s$name state $state; $::lateForm.e$name state $state
    }
}
proc applyLateEngine {} {
    foreach name [array names ::lateText] {lateTextEntered $name}
    set pairs [list late_network [lateNetworkKey]]
    set db $::lateScale(direct_gain)
    lappend pairs direct_gain [expr {min(4.0, pow(10, $db / 20.0))}]
    foreach name {coupled_decay_ratio coupled_level_db air_temperature air_humidity} {lappend pairs $name $::lateScale($name)}
    if {[catch {safe room_options_set {*}$pairs}]} {return 0}
    invalidate; refreshAll
    return 1
}
# Editable piano roll with snapped tick positions, scroll, zoom, note movement and resize.
proc pianoEditor {} {
    set ::rollPPQ [safe midi_ppq]; set ::rollZoom 100; set ::rollSnap 4; set ::rollTick 0; set ::rollSelection -1; set ::rollDrag {}; set ::rollPan {}; set ::rollRoute ""; set ::rollRouteList {}
    foreach r [studio midi_routes] {lappend ::rollRouteList "[expr {[lindex $r 0]+1}]:[expr {[lindex $r 1]+1}]"}
    if {[llength $::rollRouteList]} {set ::rollRoute [lindex $::rollRouteList 0]}
    dialog .piano "Piano roll / automation" 760x530
    ttk::frame .piano.bar; pack .piano.bar -fill x
    ttk::label .piano.bar.routeLabel -text {Track:channel}; pack .piano.bar.routeLabel -side left
    ttk::combobox .piano.bar.route -textvariable ::rollRoute -values $::rollRouteList -width 10; pack .piano.bar.route -side left
    ttk::label .piano.bar.grid -text Grid; pack .piano.bar.grid -side left -padx {6 2}
    ttk::combobox .piano.bar.snap -textvariable ::rollSnap -values {1 2 3 4 6 8 12 16} -state readonly -width 4; pack .piano.bar.snap -side left
    ttk::label .piano.bar.zoomLabel -text Zoom; pack .piano.bar.zoomLabel -side left
    ttk::scale .piano.bar.zoom -from 30 -to 250 -variable ::rollZoom -command {apply {{v} {rollDraw}}}; pack .piano.bar.zoom -side left
    ttk::frame .piano.events; pack .piano.events -fill x
    field .piano.events {Cursor tick} rollTick 9
    button .piano.events tempo Tempo {askValue "Tempo" "Beats per minute (10–600)" 120 {rollTempo}}
    button .piano.events auto Automation automationDialog
    button .piano.events delete {Delete event} {safe midi_edit delete_event $::rollTick; rollRefresh}
    button .piano.events undo Undo {safe midi_edit undo; set ::rollSelection -1; rollRefresh}
    ttk::frame .piano.body; pack .piano.body -fill both -expand 1
    canvas .piano.body.c -background #202020 -highlightthickness 0
    ttk::scrollbar .piano.body.x -orient horizontal -command {.piano.body.c xview}; ttk::scrollbar .piano.body.y -orient vertical -command {.piano.body.c yview}
    .piano.body.c configure -xscrollcommand {.piano.body.x set} -yscrollcommand {.piano.body.y set}
    grid .piano.body.c -row 0 -column 0 -sticky nsew; grid .piano.body.y -row 0 -column 1 -sticky ns; grid .piano.body.x -row 1 -column 0 -sticky ew; grid rowconfigure .piano.body 0 -weight 1; grid columnconfigure .piano.body 0 -weight 1
    ttk::label .piano.tip -text "Drag empty space or middle-drag to pan | Wheel to zoom | Double-click to add | Drag a note or its right edge to edit" -wraplength 720; pack .piano.tip -fill x
    ttk::label .piano.info -textvariable ::rollInfo; pack .piano.info -anchor w
    set c .piano.body.c
    bind $c <ButtonPress-1> {rollPress %x %y}
    bind $c <B1-Motion> {rollMove %x %y}
    bind $c <ButtonRelease-1> {rollRelease %x %y}
    bind $c <Double-Button-1> {rollAdd %x %y}
    bind $c <Button-3> {rollDeleteAt %x %y}
    bind $c <ButtonPress-2> {%W scan mark %x %y}
    bind $c <B2-Motion> {%W scan dragto %x %y 1}
    bind $c <MouseWheel> {rollWheel %x %D; break}
    bind $c <Button-4> {rollWheel %x 120; break}
    bind $c <Button-5> {rollWheel %x -120; break}
    bind .piano <Delete> {rollDelete}
    bind .piano <Control-z> {safe midi_edit undo; set ::rollSelection -1; rollRefresh}
    bind .piano.bar.route <<ComboboxSelected>> {rollDraw}
    rollDraw; .piano.body.c yview moveto .42
}
proc rollX {t} {expr {65+$t*$::rollZoom/double($::rollPPQ)}}
proc rollY {n} {expr {42+(127-$n)*18}}
proc rollCoords {x y} {set c .piano.body.c; list [$c canvasx $x] [$c canvasy $y]}
proc rollTickAt {x} {set q [expr {$::rollPPQ/double($::rollSnap)}]; expr {max(0,round(round(($x-65)*$::rollPPQ/$::rollZoom/$q)*$q))}}
proc rollPitchAt {y} {expr {max(0,min(127,127-int(floor(($y-42)/18))))}}
proc rollDraw {} {
    if {![winfo exists .piano.body.c]} {return}; set c .piano.body.c; $c delete all; set ::rollRows [studio midi_note_rows]
    set events [studio midi_events]
    set end [expr {$::rollPPQ*8}]; foreach n $::rollRows {set end [expr {max($end,[lindex $n 4]+$::rollPPQ*4)}]}; foreach e $events {set end [expr {max($end,[lindex $e 0]+$::rollPPQ*4)}]}
    set w [rollX $end]; $c configure -scrollregion [list 0 0 $w [expr {42+128*18}]]
    for {set n 0} {$n<128} {incr n} {set y [rollY $n]; set dark [expr {$n%12 in {1 3 6 8 10}}]; $c create rectangle 0 $y $w [expr {$y+18}] -fill [expr {$dark?"#303030":"#404040"}] -outline #202020; $c create text 30 [expr {$y+9}] -text $n -fill white -font {TkDefaultFont 9}}
    set step [expr {max($::rollPPQ,ceil($end/1000.0/$::rollPPQ)*$::rollPPQ)}]; for {set t 0} {$t<=$end} {set t [expr {$t+$step}]} {set x [rollX $t]; $c create line $x 20 $x [expr {42+128*18}] -fill #686868; $c create text $x 10 -text [format %g [expr {1+$t/double($::rollPPQ)}]] -fill white -anchor w}
    foreach event $events {
        lassign $event tick description
        set x [rollX $tick]
        $c create line $x 28 $x [expr {42+128*18}] -fill #a0a0a0 -dash {3 4}
        if {[scan $description "Tempo %f BPM" bpm] == 1} {
            $c create text $x 23 -text "[format %g $bpm] BPM" -fill white -anchor w
        }
    }
    set ::rollInfo "[llength $::rollRows] notes | [llength $events] timeline events"
    set i 0; foreach n $::rollRows {lassign $n tr ch pitch a b vel; set y [rollY $pitch]; set x [rollX $a]; set xx [expr {max($x+2,[rollX $b])}]; set same [expr {"[expr {$tr+1}]:[expr {$ch+1}]" eq $::rollRoute}]; $c create rectangle $x [expr {$y+1}] $xx [expr {$y+17}] -outline [expr {$i==$::rollSelection?"white":"#202020"}] -fill [expr {$same?"#d6d6d6":"#838383"}] -tags [list note note$i]; incr i}
    set x [rollX $::rollTick]; $c create line $x 20 $x [expr {42+128*18}] -fill #f5f5f5 -width 2 -tags cursor
}
proc rollHit {x y} {set c .piano.body.c; foreach item [lreverse [$c find overlapping $x $y $x $y]] {foreach tag [$c gettags $item] {if {[regexp {^note([0-9]+)$} $tag -> id]} {return $id}}}; return -1}
proc rollWheel {x delta} {
    if {$delta == 0} {return}
    set c .piano.body.c
    set old $::rollZoom
    set tick [expr {([$c canvasx $x]-65)*$::rollPPQ/$old}]
    set steps [expr {max(-4,min(4,$delta/120.0))}]
    set ::rollZoom [expr {max(30,min(250,$old*pow(1.2,$steps)))}]
    if {$::rollZoom == $old} {return}
    rollDraw
    set extent [lindex [$c cget -scrollregion] 2]
    $c xview moveto [expr {([rollX $tick]-$x)/$extent}]
}
proc rollPress {screenX screenY} {
    lassign [rollCoords $screenX $screenY] x y
    set ::rollSelection [rollHit $x $y]
    set ::rollDrag {}; set ::rollPan {}; unset -nocomplain ::rollCandidate
    if {$::rollSelection < 0} {
        .piano.body.c scan mark $screenX $screenY
        set ::rollPan [list $screenX $screenY 0]
        return
    }
    set ::rollTick [rollTickAt $x]
    set n [lindex $::rollRows $::rollSelection]
    set resize [expr {abs($x-[rollX [lindex $n 4]])<=6}]
    set ::rollDrag [list $::rollSelection $n $::rollTick [rollPitchAt $y] $resize]
    rollDraw
}
proc rollMove {x y} {
    if {[llength $::rollPan]} {
        lassign $::rollPan startX startY moved
        if {$moved || abs($x-$startX)>3 || abs($y-$startY)>3} {
            .piano.body.c scan dragto $x $y 1
            lset ::rollPan 2 1
        }
        return
    }
    if {![llength $::rollDrag]} {return}
    lassign [rollCoords $x $y] x y
    lassign $::rollDrag id n t pitch resize
    lassign $n tr ch key a b v
    set delta [expr {[rollTickAt $x]-$t}]
    if {$resize} {
        set b [expr {max($a+1,$b+$delta)}]
    } else {
        set delta [expr {max(-$a,$delta)}]
        incr a $delta
        incr b $delta
        set key [expr {max(0,min(127,$key+[rollPitchAt $y]-$pitch))}]
    }
    set ::rollCandidate [list $tr $ch $key $a $b $v]
    set yy [rollY $key]
    .piano.body.c coords note$id [rollX $a] [expr {$yy+1}] [expr {max([rollX $a]+2,[rollX $b])}] [expr {$yy+17}]
}
proc rollRelease {x y} {
    if {[llength $::rollPan] && ![lindex $::rollPan 2]} {
        set ::rollTick [rollTickAt [.piano.body.c canvasx $x]]
        rollDraw
    }
    set ::rollPan {}
    if {[info exists ::rollCandidate] && [llength $::rollDrag]} {
        set id [lindex $::rollDrag 0]
        set n $::rollCandidate
        unset ::rollCandidate
        if {$n ne [lindex $::rollDrag 1]} {safe midi_edit note $id {*}$n; rollRefresh}
    }
    set ::rollDrag {}
}
proc rollAdd {x y} {set ::rollDrag {}; set ::rollPan {}; catch {unset ::rollCandidate}; lassign [rollCoords $x $y] x y; if {[rollHit $x $y]>=0} {return}; if {![regexp {^([1-9][0-9]*):([1-9][0-9]*)$} $::rollRoute -> tr ch]} {error "Enter the track and channel starting at 1"}; set a [rollTickAt $x]; set b [expr {$a+max(1,round($::rollPPQ/double($::rollSnap)))}]; safe midi_edit note -1 [expr {$tr-1}] [expr {$ch-1}] [rollPitchAt $y] $a $b 100; rollRefresh}
proc rollDeleteAt {x y} {lassign [rollCoords $x $y] x y; set ::rollSelection [rollHit $x $y]; rollDelete}
proc rollDelete {} {if {$::rollSelection>=0} {safe midi_edit delete_note $::rollSelection; set ::rollSelection -1; rollRefresh}}
proc rollRefresh {} {refreshMidi; rollDraw}
proc rollTempo {bpm} {safe midi_edit tempo $::rollTick $bpm; rollRefresh}
proc automationDialog {} {
    set ::automationTick $::rollTick; lassign [safe midi_automation_rows $::automationTick] ::automationStops ::automationCouplers ::automationTrem
    dialog .automation "Automation at tick $::automationTick" 680x430
    ttk::notebook .automation.tabs; pack .automation.tabs -fill both -expand 1
    foreach {id label} {stops Registration couplers Couplers trem Tremulant} {ttk::frame .automation.tabs.$id; .automation.tabs add .automation.tabs.$id -text $label}
    set f .automation.tabs.stops; canvas $f.c -highlightthickness 0; ttk::scrollbar $f.y -command [list $f.c yview]; $f.c configure -yscrollcommand [list $f.y set]; pack $f.y -side right -fill y; pack $f.c -fill both -expand 1; ttk::frame $f.c.inner; $f.c create window 0 0 -window $f.c.inner -anchor nw; bind $f.c.inner <Configure> [list configureScroll $f.c]
    foreach r $::automationStops {lassign $r i div name on; set ::autoStop($i) $on; ttk::checkbutton $f.c.inner.s$i -text "$div — $name" -variable ::autoStop($i); pack $f.c.inner.s$i -anchor w}
    set f .automation.tabs.couplers; set i 0; foreach r $::automationCouplers {lassign $r a b on; set ::autoCp($i) $on; ttk::checkbutton $f.c$i -text "$a plays $b" -variable ::autoCp($i); pack $f.c$i -anchor w; incr i}
    set f .automation.tabs.trem; set i 0; foreach r $::automationTrem {lassign $r d rate depth; set ::autoRate($i) $rate; set ::autoDepth($i) $depth; ttk::label $f.d$i -text $d; ttk::entry $f.r$i -textvariable ::autoRate($i) -width 10; ttk::entry $f.p$i -textvariable ::autoDepth($i) -width 10; grid $f.d$i $f.r$i $f.p$i -sticky w; incr i}; ttk::label $f.info -text {Rate: 0.1–12 Hz | Depth: 0–0.5}; grid $f.info -columnspan 3
    ttk::button .automation.apply -text {Apply at cursor} -command applyAutomation; pack .automation.apply; grab set .automation
}
proc configureScroll {c} {$c configure -scrollregion [$c bbox all]}
proc applyAutomation {} {set args {}; foreach r $::automationStops {set i [lindex $r 0]; if {$::autoStop($i)} {lappend args stop $i}}; set i 0; foreach r $::automationCouplers {if {$::autoCp($i)} {lappend args coupler {*}[lrange $r 0 1]}; incr i}; set i 0; foreach r $::automationTrem {lappend args trem [lindex $r 0] $::autoRate($i) $::autoDepth($i); incr i}; safe midi_edit automation $::automationTick {*}$args; destroy .automation; rollRefresh}
proc midiRegistration {} {
    if {[studio midi_wet] eq ""} {
        tk_messageBox -icon info -message "Load a MIDI file or open a MIDI project first."
        return
    }
    if {[winfo exists .mreg]} {raise .mreg; return}
    dialog .mreg "MIDI initial registration" 740x460
    wm minsize .mreg 530 300
    ttk::frame .mreg.actions
    pack .mreg.actions -side bottom -fill x -padx 8 -pady 6
    button .mreg.actions couplers Couplers {couplerDialog midi}
    button .mreg.actions audition {Audition this division} auditionMidiRegistrationDivision
    button .mreg.actions close Close {destroy .mreg}
    ttk::notebook .mreg.divisions
    pack .mreg.divisions -fill both -expand 1 -padx 8 -pady 8
    refreshMidiRegistration
}

proc refreshMidiRegistration {} {
    if {![winfo exists .mreg]} {return}
    if {[studio midi_wet] eq ""} {destroy .mreg; return}
    set tabs .mreg.divisions
    set previous [$tabs select]
    foreach page [$tabs tabs] {destroy $page}
    array unset ::midiRegistrationOn

    # Group the display by division while retaining the original stop index.
    set byDivision {}
    set index 0
    foreach stop [studio midi_registration] {
        lassign $stop state division name
        dict lappend byDivision $division [list $index $state $name]
        incr index
    }
    foreach division [studio midi_keyboard_divisions] {
        set page $tabs.d$division
        ttk::frame $page
        set stops {}
        if {[dict exists $byDivision $division]} {set stops [dict get $byDivision $division]}
        $tabs add $page -text "[string totitle $division] ([llength $stops])"
        if {![llength $stops]} {
            ttk::label $page.empty -text "No stops assigned to this division."
            pack $page.empty -anchor w -padx 12 -pady 10
            continue
        }
        buildMidiStopCards $page $stops
    }
    if {$previous in [$tabs tabs]} {
        $tabs select $previous
    } else {
        set page $tabs.d$::midiKeyboardDivision
        if {$page in [$tabs tabs]} {$tabs select $page}
    }
}

proc buildMidiStopCards {page stops} {
    set canvas [canvas $page.c -background $::paper -highlightthickness 0]
    ttk::scrollbar $page.scroll -orient vertical -command [list $canvas yview]
    $canvas configure -yscrollcommand [list $page.scroll set]
    pack $page.scroll -side right -fill y
    pack $canvas -side left -fill both -expand 1
    set cards [ttk::frame $canvas.cards -padding 8]
    $canvas create window 0 0 -anchor nw -window $cards -tags cards
    bind $canvas <Configure> [list $canvas itemconfigure cards -width %w]
    bind $cards <Configure> [list updateMidiStopScroll $canvas]
    grid columnconfigure $cards {0 1} -weight 1 -uniform stop
    foreach widget [list $canvas $cards] {bindMidiStopScroll $widget $canvas}
    set position 0
    foreach stop $stops {
        lassign $stop index state name
        set ::midiRegistrationOn($index) [expr {$state eq "On"}]
        set card [ttk::checkbutton $cards.stop$index -text $name \
            -variable ::midiRegistrationOn($index) -command [list toggleMidiStop $index]]
        grid $card -row [expr {$position / 2}] -column [expr {$position % 2}] -sticky ew -padx 3 -pady 3 -ipadx 6 -ipady 6
        bindMidiStopScroll $card $canvas
        incr position
    }
}

proc updateMidiStopScroll {canvas} {
    $canvas configure -scrollregion [$canvas bbox cards]
}

proc bindMidiStopScroll {widget canvas} {
    bind $widget <MouseWheel> [list scrollMidiStops $canvas %D]
    bind $widget <Button-4> [list scrollMidiStops $canvas 1]
    bind $widget <Button-5> [list scrollMidiStops $canvas -1]
}

proc scrollMidiStops {canvas delta} {
    $canvas yview scroll [expr {$delta > 0 ? -1 : 1}] units
}

proc toggleMidiStop {index} {
    if {[catch {safe midi_edit registration $index}]} {
        set ::midiRegistrationOn($index) [expr {!$::midiRegistrationOn($index)}]
    }
}

proc auditionMidiRegistrationDivision {} {
    set page [.mreg.divisions select]
    if {$page eq ""} {return}
    set division [string range $page [string length ".mreg.divisions.d"] end]
    .tabs select .tabs.midi
    set ::audioDivision $division
    keyboardDivisionChanged
    raise .
    focus .keyboard
}

proc midiEvents {} {dialog .events "Tempo, meter and automation map" 570x370; set t [table .events list {Tick Event} {100 400} 12]; fill $t [safe midi_events]}
# Additional audition tools and live stereo monitor.
proc voiceCatalogue {} {
    set initial [initialDirectory voices]
    if {[llength $initial]} {
        set folder [lindex $initial 1]
    } else {
        set folder [tk_chooseDirectory -title "Choose a folder of voice banks" -mustexist 1]
        if {$folder eq ""} {return}
    }
    set rows [safe voice_catalogue $folder]
    if {![llength $rows]} {
        tk_messageBox -message "No voice banks found in the selected folder."
        return
    }
    dialog .catalogue "Voice catalogue" 650x430
    set ::catalogueRows $rows
    set ::catalogueTable [table .catalogue list {Model Register Multiplier} {90 260 100} 12]
    set ::catalogueModel All; ttk::frame .catalogue.bar; pack .catalogue.bar -fill x
    ttk::combobox .catalogue.bar.model -textvariable ::catalogueModel -values {All flue reed} -state readonly -width 10; pack .catalogue.bar.model -side left
    button .catalogue.bar load Load loadCatalogueVoice; button .catalogue.bar close Close {destroy .catalogue}
    bind .catalogue.bar.model <<ComboboxSelected>> {filterCatalogue}; bind $::catalogueTable <Double-1> {loadCatalogueVoice}; filterCatalogue
}
proc filterCatalogue {} {set ::filteredCatalogue {}; foreach row $::catalogueRows {if {$::catalogueModel eq "All" || [lindex $row 0] eq $::catalogueModel} {lappend ::filteredCatalogue $row}}; set rows {}; foreach r $::filteredCatalogue {lappend rows [lrange $r 0 2]}; fill $::catalogueTable $rows}
proc loadCatalogueVoice {} {set i [selected $::catalogueTable]; if {![confirmReplace voice]} {return}; safe new voice [lindex [lindex $::filteredCatalogue $i] 3]; set ::checkoutVoice ""; invalidate; refreshVoice; destroy .catalogue}
proc footageDialog {} {
    dialog .footage "Footage and multiplier" 440x180
    set ::footageValue [fieldLookup voice /frequency_multiplier]
    ttk::label .footage.label -text "Footage (feet), a fraction or a multiplier. Retune after changing." -wraplength 410; pack .footage.label -fill x
    ttk::combobox .footage.value -textvariable ::footageValue -values [list "32'" "16'" "10 2/3'" "8'" "5 1/3'" "4'" "3 1/5'" "2 2/3'" "2'" "1 3/5'" "1 1/3'" "1'" "2/3'" "1/2'" "1/3'"]; pack .footage.value -fill x -padx 8 -pady 8
    ttk::button .footage.apply -text Apply -command applyFootage; pack .footage.apply; grab set .footage
}
proc applyFootage {} {
    set text [string trim $::footageValue]; set isFeet [string match *' $text]; set text [string trimright $text "'"]
    if {[regexp {^([0-9]+) ([0-9]+)/([0-9]+)$} $text -> w a b]} {set value [expr {$w+double($a)/$b}]} elseif {[regexp {^([0-9]+)/([0-9]+)$} $text -> a b]} {set value [expr {double($a)/$b}]} else {set value [expr {double($text)}]}
    if {$isFeet} {set value [expr {8./$value}]}; voiceFootage $value; destroy .footage; set ::status {Multiplier changed — retuning recommended}
}
proc playSelected {} {
    if {[llength $::pressed]} {releaseKeys; return}
    if {[currentWorkspace] eq "midi"} {toggleMidiPlayback; return}
    set n [expr {[currentWorkspace] eq "voice"?$::voiceNote:$::selectedNote}]
    set ::audition 1; note $n 1
}
proc syncMidiTransport {} {
    if {![winfo exists .tabs.midi.actions.play]} {return}
    set playing [studio midi_playing]
    .tabs.midi.actions.play configure -text [expr {$playing ? "Stop" : "Play"}]
    .tabs.midi.actions.pause configure \
        -text [expr {[studio midi_paused] ? "Resume" : "Pause"}] \
        -state [expr {$playing ? "normal" : "disabled"}]
}
# Manual keys and the sequencer share one PortAudio stream.
proc resetMidiKeyboardAudio {} {
    if {$::audioReady && $::preparedWorkspace eq "midi"} {halt}
}
proc toggleMidiPlayback {} {
    resetMidiKeyboardAudio
    try {safe midi_play_stop $::volumeDb(midi)} finally {syncMidiTransport}
}
proc toggleMidiPause {} {
    try {safe midi_pause_resume} finally {syncMidiTransport}
}
proc volumeChanged {workspace value} {
    set ::volumeLabel($workspace) "[format %.1f $value] dB"
    studio audio_gain $workspace $value
}
proc wetChanged {} {
    if {$::audioReady} {safe audio_wet $::wet $::dryPreview}
}
proc wetSliderChanged {value} {
    set db [format %.1f $value]
    set ::wetLabel "$db dB"
    if {[currentWorkspace] eq "midi"} {
        studio midi_wet $db
    } elseif {$::audioReady && $::wetTimer eq ""} {
        set ::wetTimer [after 20 {set ::wetTimer ""; wetChanged}]
    }
}
proc resetWet {} {
    if {[currentWorkspace] eq "midi"} {
        resetMidiKeyboardAudio
        studio midi_wet auto
        syncMidiWet
        return
    }
    set mix [fieldLookup organ /acoustics/room/wet]
    if {$mix <= 0} {
        set ::wet -80
    } elseif {$mix >= 1} {
        set ::wet 24
    } else {
        set ::wet [expr {max(-80,min(24,20*log10(tan(acos(-1)*$mix/2))))}]
    }
    set ::wetLabel "[format %.1f $::wet] dB"
    wetChanged
}
proc syncMidiWet {} {
    set value [studio midi_wet]
    if {[string is double -strict $value] && $value >= -80 && $value <= 24} {
        set ::wet $value
        set ::wetLabel "[format %.1f $value] dB"
    } else {
        set ::wet -12
        set ::wetLabel [expr {$value eq "auto" ? "Auto" : "-12.0 dB"}]
    }
    foreach control {.transport.wet .transport.room} {
        $control state [expr {$value eq "" ? "disabled" : "!disabled"}]
    }
}
proc midiInputDialog {} {
    if {[winfo exists .midiInput]} {raise .midiInput; return}
    dialog .midiInput "MIDI input" 520x320
    set ::midiInputTable [table .midiInput devices {ID Device} {60 380} 7]
    ttk::frame .midiInput.actions; pack .midiInput.actions -fill x -padx 6
    ttk::label .midiInput.actions.label -text Channel; pack .midiInput.actions.label -side left
    set ::midiChannelDraft $::midiChannel
    ttk::combobox .midiInput.actions.channel -textvariable ::midiChannelDraft -state readonly -width 5         -values {All 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16}
    pack .midiInput.actions.channel -side left -padx 4
    button .midiInput.actions apply Apply applyMidiInput
    button .midiInput.actions refresh Refresh refreshMidiInputs
    button .midiInput.actions close Close {destroy .midiInput}
    refreshMidiInputs
}
proc refreshMidiInputs {} {
    set rows [studio midi_inputs]
    fill $::midiInputTable $rows
    foreach row [$::midiInputTable children {}] {
        if {[lindex [$::midiInputTable item $row -values] 0] == $::midiDevice} {
            $::midiInputTable selection set $row
            break
        }
    }
}
proc applyMidiInput {} {
    lassign [$::midiInputTable item [selected $::midiInputTable] -values] id name
    set ::midiDevice [safe midi_input $id]
    set ::midiChannel $::midiChannelDraft
    releaseMidi
    set ::status "MIDI input: $name"
    destroy .midiInput
}
proc releaseMidiKey {key} {
    if {![dict exists $::midiHeld $key]} {return}
    lassign [dict get $::midiHeld $key] division down
    dict unset ::midiHeld $key
    if {$::audioReady} {studio note $division [lindex $key 1] 0}
}
proc releaseMidi {{channel ""}} {
    foreach key [dict keys $::midiHeld] {
        if {$channel eq "" || [lindex $key 0] == $channel} {releaseMidiKey $key}
    }
    if {$channel eq ""} {set ::midiSustain {}} else {dict unset ::midiSustain $channel}
    paintKeyboard
}
proc midiInputEvent {message} {
    if {$message < 0} {releaseMidi; return}
    if {!$::audition} {return}
    if {[currentWorkspace] eq "midi" && [studio midi_playing]} {return}
    set channel [expr {($message & 15) + 1}]
    if {$::midiChannel ne "All" && $channel != $::midiChannel} {return}
    set type [expr {$message & 240}]
    set n [expr {($message >> 8) & 127}]
    set value [expr {($message >> 16) & 127}]
    set key [list $channel $n]
    if {$type == 144 && $value != 0} {
        if {!$::audioReady} {
            set sustain $::midiSustain
            prepare
            set ::midiSustain $sustain
        }
        set division [lsearch -exact $::audioDivisions $::audioDivision]
        if {$division < 0} {return}
        if {[dict exists $::midiHeld $key]} {
            if {[lindex [dict get $::midiHeld $key] 1]} {return}
            releaseMidiKey $key
        }
        studio note $division $n 1
        dict set ::midiHeld $key [list $division 1]
    } elseif {$type == 128 || $type == 144} {
        if {![dict exists $::midiHeld $key]} {return}
        if {[dict exists $::midiSustain $channel]} {
            dict set ::midiHeld $key [lreplace [dict get $::midiHeld $key] 1 1 0]
        } else {
            releaseMidiKey $key
        }
    } elseif {$type == 176} {
        if {$n == 120 || $n == 123} {releaseMidi $channel}
        if {$n == 64 || $n == 121} {
            if {$n == 64 && $value >= 64} {
                dict set ::midiSustain $channel 1
            } else {
                dict unset ::midiSustain $channel
                dict for {held state} $::midiHeld {
                    if {[lindex $held 0] == $channel && ![lindex $state 1]} {releaseMidiKey $held}
                }
            }
        }
    }
}
proc pollMidiInput {} {
    try {
        if {$::midiDevice >= 0} {
            set messages [studio midi_input_poll]
            foreach message $messages {midiInputEvent $message}
            if {[llength $messages]} {paintKeyboard}
        }
    } on error {error} {
        halt
        set ::status $error
    } finally {
        after 10 pollMidiInput
    }
}
proc toggleRegistration {} {safe toggle_stop [selected $::registration]; refreshOrgan}
proc toggleRegistrationAt {x y} {
    set row [$::registration identify item $x $y]
    if {$row eq ""} {return}
    $::registration selection set $row
    toggleRegistration
}
proc mappingDialog {} {
    lassign [safe stop_mapping $::selectedNote] sec rows; dialog .mapping "Sounding ranks — MIDI $::selectedNote" 620x370
    set t [table .mapping data {Register TargetHz dB Status} {190 125 90 125} 10]; fill $t $rows
    ttk::label .mapping.section -text "Section [expr {$sec+1}] — nominal A440 with rank detuning"; pack .mapping.section -fill x
}
# Live waveform monitor: the dry trigger and all three traces share the same
# native sample timeline. Normalization affects display coordinates only.
set ::scopeMode {Wet / Stereo}
set ::scopeNormalize 1
set ::scopeData {}
set ::scopeInfo {Start playback}
set ::scopeTuner {Tuner: —}
set ::scopeDiagnostics {}
proc refreshScopeDiagnostics {} {
    set ::scopeDiagnostics {}
    if {[currentWorkspace] eq "voice"} {catch {set ::scopeDiagnostics [studio voice_diagnostics $::voiceNote]}}
}
# The Voices tab shows the tuner and the waveform beside the parameters, as in the
# Python Studio; Monitor opens the same view in its own window for the other tabs.
proc buildVoiceMonitor {parent} {
    ttk::label $parent.tuner -textvariable ::scopeTuner -style Section.TLabel -wraplength 380
    pack $parent.tuner -fill x -pady {2 4}
    set tabs [ttk::notebook $parent.tabs]
    pack $tabs -fill both -expand 1
    set wave [ttk::frame $tabs.wave -padding 6]
    $tabs add $wave -text Waveform
    # The canvas is packed last and takes the remaining space, so that the waveform stays
    # visible at the smallest window size.
    ttk::label $wave.diagnostics -textvariable ::scopeDiagnostics
    pack $wave.diagnostics -fill x -pady {0 3}
    ttk::frame $wave.source
    ttk::label $wave.source.label -text "Waveform source"
    ttk::combobox $wave.source.mode -textvariable ::scopeMode -state readonly -width 13         -values {Dry {Wet / Left} {Wet / Right} {Wet / Stereo}}
    ttk::checkbutton $wave.source.normalize -text "Normalize amplitude" -variable ::scopeNormalize -command drawScope
    pack $wave.source.label $wave.source.mode $wave.source.normalize -side left -padx {0 6}
    pack $wave.source -fill x
    bind $wave.source.mode <<ComboboxSelected>> drawScope
    ttk::label $wave.info -textvariable ::scopeInfo -wraplength 380
    pack $wave.info -side bottom -anchor w
    set ::voiceScopeCanvas [canvas $wave.c -height 110 -background #181818 -highlightthickness 0]
    pack $wave.c -fill both -expand 1 -pady {4 2}
    bind $wave.c <Configure> drawScope
    set reverb [ttk::frame $tabs.reverb -padding 6]
    $tabs add $reverb -text VibeVerb
    ttk::checkbutton $reverb.dry -text "Dry diagnostic" -variable ::dryPreview -command wetChanged
    pack $reverb.dry -anchor w -pady 2
    ttk::label $reverb.room -textvariable ::voiceRoomText -wraplength 360
    pack $reverb.room -anchor w -pady 2
    ttk::label $reverb.note -wraplength 360 \
        -text "Preview wet is local. Save room settings in Organ (.organ.json)."
    pack $reverb.note -anchor w -pady 2
    set details [ttk::frame $tabs.details -padding 6]
    $tabs add $details -text "Pipe details"
    ttk::label $details.text -textvariable ::voicePipeDetails -wraplength 360 -justify left
    pack $details.text -fill x -pady 4
}
proc scopeDialog {} {
    if {[winfo exists .monitor]} {raise .monitor; return}
    dialog .monitor "Waveform and tuner" 670x350
    ttk::frame .monitor.bar; pack .monitor.bar -fill x -padx 6 -pady 4
    ttk::label .monitor.bar.label -text {Waveform source}; pack .monitor.bar.label -side left
    ttk::combobox .monitor.bar.mode -textvariable ::scopeMode -values {Dry {Wet / Left} {Wet / Right} {Wet / Stereo}} -state readonly -width 17; pack .monitor.bar.mode -side left -padx 4
    bind .monitor.bar.mode <<ComboboxSelected>> drawScope
    ttk::checkbutton .monitor.bar.norm -text {Normalize amplitude} -variable ::scopeNormalize -command drawScope; pack .monitor.bar.norm -side left
    ttk::label .monitor.tuner -textvariable ::scopeTuner -wraplength 640; pack .monitor.tuner -fill x -padx 6
    ttk::label .monitor.diagnostics -textvariable ::scopeDiagnostics -wraplength 640; pack .monitor.diagnostics -fill x -padx 6
    refreshScopeDiagnostics
    canvas .monitor.c -background #181818 -highlightthickness 0; pack .monitor.c -fill both -expand 1 -padx 6
    bind .monitor.c <Configure> {drawScope}
    ttk::label .monitor.info -textvariable ::scopeInfo -wraplength 640; pack .monitor.info -fill x -padx 6 -pady 2
    ttk::label .monitor.peak -textvariable ::meterText; pack .monitor.peak -anchor w -padx 6 -pady 2
    drawScope
}
proc scopeCanvases {} {
    set canvases {}
    if {[winfo exists .monitor.c]} {lappend canvases .monitor.c}
    if {[info exists ::voiceScopeCanvas] && [winfo exists $::voiceScopeCanvas]} {lappend canvases $::voiceScopeCanvas}
    return $canvases
}
proc clearScope {} {
    set ::scopeData {}; set ::scopeInfo {Start playback}; set ::scopeTuner {Tuner: —}
    foreach c [scopeCanvases] {$c delete all}
}
proc scopeNoteName {f} {
    set n [expr {round(69+12*log($f/440.)/log(2.))}]
    return "[lindex {C C# D D# E F F# G G# A A# B} [expr {($n%12+12)%12}]][expr {int(floor($n/12.))-1}]"
}
proc drawScope {} {
    foreach c [scopeCanvases] {drawScopeOn $c}
}
proc drawScopeOn {c} {
    if {![llength $::scopeData]} {return}
    $c delete waveform grid
    lassign $::scopeData peak left right dry positions span locked measured target hasDry settled
    if {$target>0 && $measured>0} {
        set cents [expr {1200*log($measured/$target)/log(2.)}]
        set ::scopeTuner [format {Tuner: %s | %.5f Hz | %+.2f cents relative to target} [scopeNoteName $measured] $measured $cents]
    } elseif {$target>0 && !$settled} {set ::scopeTuner {Tuner: settling…}} elseif {$target>0} {set ::scopeTuner {Tuner: signal unstable, non-periodic or too weak}} else {set ::scopeTuner {Tuner: single-note Voice Editor audition required}}
    if {$::scopeMode eq "Dry" && !$hasDry} {set ::scopeInfo {Dry signal unavailable for rendered MIDI preview}; return}
    if {[llength $positions]<2} {set ::scopeInfo {Collecting waveform…}; return}
    $c delete all
    set w [winfo width $c]; set h [winfo height $c]; if {$w<60||$h<30} {return}
    set l 48; set r [expr {$w-12}]; set t 12; set b [expr {$h-25}]
    switch -- $::scopeMode {
        Dry {set traces [list [list $dry #eeeeee Dry]]}
        {Wet / Left} {set traces [list [list $left #eeeeee L]]}
        {Wet / Right} {set traces [list [list $right #b3b3b3 R]]}
        default {set traces [list [list $left #eeeeee L] [list $right #b3b3b3 R]]}
    }
    set actual 0.; foreach trace $traces {foreach v [lindex $trace 0] {set actual [expr {max($actual,abs($v))}]}}
    set scale [expr {$::scopeNormalize && $actual>0 ? $actual : max(1.,$actual)}]
    set axis [expr {$::scopeNormalize?1.:$scale}]
    foreach fraction {-1. -.5 0. .5 1.} {
        set py [expr {$t+(1-$fraction)*($b-$t)/2.}]
        $c create line $l $py $r $py -fill [expr {$fraction==0?"#626262":"#353535"}] -tags grid
        $c create text [expr {$l-6}] $py -text [format %.2g [expr {$fraction*$axis}]] -anchor e -fill #c0c0c0 -tags grid
    }
    for {set i 0} {$i<4} {incr i} {
        set px [expr {$l+$i*($r-$l)/3.}]
        $c create line $px $t $px $b -fill #414141 -dash {3 4} -tags grid
        $c create text $px [expr {$b+3}] -text [format %.3f [expr {$span*$i/3.}]] -anchor n -fill #c0c0c0 -tags grid
    }
    foreach trace $traces {
        lassign $trace values color label; set coords {}
        if {[llength $values] < 2} continue
        foreach x $positions y $values {lappend coords [expr {$l+$x*($r-$l)}] [expr {$t+(1-$y/$scale)*($b-$t)/2.}]}
        set dash {}; if {$label eq "R" && [llength $traces]==2} {set dash {4 3}}
        $c create line $coords -fill $color -width 1 -dash $dash -tags {waveform live}
    }
    set pitch [expr {$locked?[format {%.2f Hz (dry pitch)} $measured]:"Unlocked — display span only"}]
    set db [expr {$actual>0?[format {%.1f} [expr {20*log10($actual)}]]:"-inf"}]
    set scaling [expr {$::scopeNormalize?"Normalized":"Absolute"}]
    set ::scopeInfo "$::scopeMode | $pitch | $scaling | actual peak: $db dBFS | time: ms"
    if {[llength $traces]==2} {append ::scopeInfo { | L: solid, R: dashed}}
}
proc drawVoiceMonitor {frame} {
    set ::scopeData $frame
    if {[info exists ::voiceScopeCanvas]} {drawScopeOn $::voiceScopeCanvas}
}
proc updateAudioMonitor {} {
    set active [winfo exists .monitor.c]
    set embedded [expr {$::audioReady && [currentWorkspace] eq "voice"}]
    if {[catch {studio audio_monitor [expr {$active || $embedded ? "waveform" : "meter"}]} a] || $a eq ""} {return}
    set peak [lindex $a 0]
    set ::meterText [expr {$peak>0?[format "Peak %.1f dBFS%s" [expr {20*log10($peak)}] [expr {$peak>1?" — clipping":""}]]:"Peak -inf dBFS"}]
    if {$active || $embedded} {set ::scopeData $a; drawScope}
}
proc monitorPoll {} {
    updateAudioMonitor
    after 100 monitorPoll
}
proc confirmReplace {kind} {if {[catch {studio dirty $kind} result]||!$result} {return 1}; return [expr {[tk_messageBox -type yesno -icon warning -message "Discard unsaved $kind changes?"] eq "yes"}]}
proc confirmExit {} {foreach k {voice stop organ midi} {if {![confirmReplace $k]} {return}}; catch {studio cancel}; halt; destroy .}
proc workspaceChanged {} {
    set k [currentWorkspace]; if {$::lastWorkspace ne "" && $::lastWorkspace ne $k} {set ::wetByWorkspace($::lastWorkspace) $::wet; set ::dryByWorkspace($::lastWorkspace) $::dryPreview}
    if {$::lastWorkspace ne $k} {set ::wet $::wetByWorkspace($k); set ::dryPreview $::dryByWorkspace($k)}
    if {$::wetTimer ne ""} {after cancel $::wetTimer; set ::wetTimer ""}
    set previousWorkspace $::lastWorkspace
    set ::lastWorkspace $k
    .transport.volume configure -variable ::volumeDb($k) -command [list volumeChanged $k]
    .transport.volumeValue configure -textvariable ::volumeLabel($k)
    if {$k eq "midi"} {
        .audio.divisionLabel configure -text "Keyboard division"
        refreshMidiKeyboard
        syncMidiWet
        grid remove .transport.play
        .transport.dry state disabled
    } else {
        if {$previousWorkspace eq "midi"} {
            .audio.divisionLabel configure -text Division
            .audio.division configure -values {}
            set ::audioDivision ""
        }
        set ::wetLabel "[format %.1f $::wet] dB"
        grid .transport.play
        .transport.wet state !disabled
        .transport.room state !disabled
        .transport.dry state !disabled
    }
    invalidate
    if {[winfo exists .monitor.c]} {refreshScopeDiagnostics}
}

# Stops workspace, as in the Python Stop Builder: one current keyboard section, its pipes
# with their volumes in dB, and the voice library. Typed volumes apply on Set or Return,
# and before another section, pipe or key is chosen.
set ::stopSection 0
set ::stopLevelsLoaded {}
set ::breakGrid {Octave (12)}
proc midiNoteName {n} {
    return "[lindex {C C# D D# E F F# G G# A A# B} [expr {$n % 12}]][expr {$n / 12 - 1}]"
}
proc selectedSection {} {return $::stopSection}
proc stopSectionStarts {} {lmap row [studio stop_sections] {lindex $row 0}}
proc voiceId {} {
    set row [selected $::voices]
    return [lindex $::stopLibraryIds $row]
}
proc stopSelectedRank {} {
    set s [$::ranks selection]
    if {![llength $s]} {return -1}
    return [lindex $s 0]
}
proc refreshStop {} {
    set library [studio stop_library]
    set ::stopLibraryIds [lmap row $library {lindex $row 0}]
    fill $::voices [lmap row $library {lrange $row 1 end}]
    set starts [stopSectionStarts]
    if {$::stopSection >= [llength $starts]} {set ::stopSection [expr {[llength $starts]-1}]}
    if {$::stopSection < 0} {set ::stopSection 0}
    set labels [studio stop_section_labels]
    set b .tabs.stop.breaks
    $b.current.choice configure -values $labels
    set ::stopSectionText [lindex $labels $::stopSection]
    $b.nav.previous state [expr {$::stopSection > 0 ? "!disabled" : "disabled"}]
    $b.nav.next state [expr {$::stopSection < [llength $starts]-1 ? "!disabled" : "disabled"}]
    $b.nav.remove state [expr {$::stopSection > 0 ? "!disabled" : "disabled"}]
    $b.nav.undo state [expr {[studio stop_undo_available] ? "!disabled" : "disabled"}]
    set pipes [lindex [lindex [studio stop_sections] $::stopSection] 2]
    $b.nav.clear state [expr {$pipes > 0 ? "!disabled" : "disabled"}]
    refreshBreakChoices
    drawStopOverview
    set ::stopName [fieldLookup stop /name]
    set divisions [studio organ_divisions]
    .tabs.stop.footer.division configure -values $divisions
    set ::stopDivision [fieldLookup stop /division_id]
    refreshRanks
}
proc refreshRanks {} {
    set keep [stopSelectedRank]
    fill $::ranks [studio stop_rank_rows $::stopSection $::selectedNote]
    set count [llength [$::ranks children {}]]
    if {$count} {
        if {$keep < 0 || $keep >= $count} {set keep 0}
        $::ranks selection set $keep
        $::ranks see $keep
    }
    loadStopLevels
    refreshStopMapping
}
proc loadStopLevels {} {
    set rank [stopSelectedRank]
    set args [list $::stopSection]
    if {$rank >= 0} {lappend args $rank $::selectedNote}
    lassign [studio stop_levels {*}$args] ::stopMasterDb ::stopSectionDb ::stopPipeDb ::stopKeyDb
    if {$rank < 0} {set ::stopPipeDb ""; set ::stopKeyDb ""}
    set ::stopLevelsLoaded [list $::stopSection $rank $::selectedNote \
        $::stopMasterDb $::stopSectionDb $::stopPipeDb $::stopKeyDb]
    .tabs.stop.lists.right.tools.fine state [expr {$rank >= 0 ? "!disabled" : "disabled"}]
}
# Apply typed volumes to the section, pipe and key they were loaded for. Returns 0 when
# a value is refused, so that the caller keeps the current selection.
proc commitStopLevels {} {
    if {![llength $::stopLevelsLoaded]} {return 1}
    lassign $::stopLevelsLoaded section rank note master sectionDb pipe key
    set values {}
    foreach now [list $::stopMasterDb $::stopSectionDb $::stopPipeDb $::stopKeyDb] \
            old [list $master $sectionDb $pipe $key] {
        lappend values [expr {[string trim $now] eq $old ? "" : [string trim $now]}]
    }
    if {[join $values ""] eq ""} {return 1}
    if {$rank < 0} {lset values 2 ""; lset values 3 ""}
    if {[catch {safe stop_set_levels $section $rank $note {*}$values}]} {return 0}
    stopEdited
    return 1
}
proc stopEdited {} {
    set sounding [expr {[currentWorkspace] eq "stop" && [llength $::pressed]}]
    invalidate
    refreshStop
    if {$sounding} {note $::selectedNote 1}
}
proc stopOp {op args} {safe stop_operation $op {*}$args; stopEdited}
proc refreshStopMapping {} {
    set n $::selectedNote
    set text [format "%s · MIDI %d · %.2f Hz" [midiNoteName $n] $n [expr {440*pow(2,($n-69)/12.)}]]
    set info {}
    if {![catch {studio stop_mapping $n} mapping]} {
        foreach row [lindex $mapping 1] {
            lassign $row name hz db status
            if {$status eq "Playable"} {
                lappend info [format "%s: %.2f Hz target / %.1f dB" $name $hz $db]
            } else {
                lappend info "$name: $status"
            }
        }
    }
    if {![llength $info]} {lappend info "Empty section — add voices from the left"}
    set ::stopMapping "$text  |  [join $info {  |  }]"
}
proc switchStopSection {index} {
    if {$index == $::stopSection} {return}
    if {![commitStopLevels]} {refreshStop; return}
    releaseKeys
    set starts [stopSectionStarts]
    set ::stopSection $index
    set start [lindex $starts $index]
    set end [expr {$index+1 < [llength $starts] ? [lindex $starts $index+1]-1 : 127}]
    if {$::selectedNote < $start || $::selectedNote > $end} {set ::selectedNote $start}
    refreshStop
}
proc stepStopSection {step} {switchStopSection [expr {$::stopSection + $step}]}
proc chooseStopSection {} {
    switchStopSection [lsearch -exact [.tabs.stop.breaks.current.choice cget -values] $::stopSectionText]
}
proc stopKeySelected {n} {
    commitStopLevels
    set ::selectedNote $n
    set index 0
    foreach start [stopSectionStarts] {if {$start <= $n} {set at $index}; incr index}
    if {$at != $::stopSection} {set ::stopSection $at; refreshStop} else {refreshRanks}
}
proc toggleBreakTools {} {
    set b .tabs.stop.breaks
    if {[winfo manager $b.tools] ne ""} {
        pack forget $b.tools $b.overview
        $b.current.tools configure -text "New break…"
    } else {
        pack $b.tools -fill x -pady {4 0}
        pack $b.overview -fill x -pady {4 0}
        $b.current.tools configure -text "Hide tools"
        drawStopOverview
    }
}
proc refreshBreakChoices {} {
    set step [expr {[string match Chromatic* $::breakGrid] ? 1 : [string match Half* $::breakGrid] ? 6 : 12}]
    set starts [stopSectionStarts]
    set choices {}
    for {set m $step} {$m < 128} {incr m $step} {
        if {$m ni $starts} {lappend choices "$m — [midiNoteName $m]"}
    }
    set combo .tabs.stop.breaks.tools.note
    $combo configure -values $choices
    if {[info exists ::breakChoice] && $::breakChoice in $choices} {return}
    set ::breakChoice [lindex $choices end]
    foreach choice $choices {if {[lindex $choice 0] >= $::selectedNote} {set ::breakChoice $choice; break}}
    .tabs.stop.breaks.tools.add state [expr {[llength $choices] ? "!disabled" : "disabled"}]
}
proc addStopBreak {} {
    if {$::breakChoice eq ""} {error "No available break on this grid"}
    if {![commitStopLevels]} {return}
    set start [lindex $::breakChoice 0]
    safe stop_operation empty_break $start
    set ::stopSection [lsearch -exact [stopSectionStarts] $start]
    set ::selectedNote $start
    stopEdited
    set ::status "Empty section created. Add voices from the left."
}
proc removeStopBreak {} {
    if {$::stopSection == 0} {return}
    if {[tk_messageBox -type yesno -icon question -title "Remove break" \
            -message "Remove this section and its pipe assignments? The preceding section will extend over its keys."] ne "yes"} {return}
    if {![commitStopLevels]} {return}
    safe remove_section $::stopSection
    incr ::stopSection -1
    stopEdited
    set ::status "Break removed. The preceding section now covers its keys. Undo is available."
}
proc undoStopBreak {} {
    set before [stopSectionStarts]
    if {[catch {safe stop_operation undo_break 0}]} {return}
    foreach start [stopSectionStarts] {if {$start ni $before} {set ::stopSection [lsearch -exact [stopSectionStarts] $start]; set ::selectedNote $start}}
    stopEdited
    set ::status "Break restored with its pipes, volumes and fine tuning"
}
proc clearStopSection {} {
    if {[tk_messageBox -type yesno -icon question -title "Clear section" \
            -message "Remove every pipe from this section? Imported voices remain in the library."] ne "yes"} {return}
    stopOp clear $::stopSection
    set ::status "Section emptied; library unchanged"
}
proc drawStopOverview {} {
    set c .tabs.stop.breaks.overview
    if {![winfo exists $c] || [winfo manager $c] eq ""} {return}
    $c delete all
    set w [expr {max(1, [winfo width $c])}]
    set rows [studio stop_sections]
    set index 0
    foreach row $rows {
        lassign $row start gain pipes
        set end [expr {$index+1 < [llength $rows] ? [lindex $rows $index+1 0] : 128}]
        set a [expr {$start*$w/128.}]; set b [expr {$end*$w/128.}]
        set current [expr {$index == $::stopSection}]
        $c create rectangle $a 0 $b 24 -outline $::paper \
            -fill [expr {$current ? $::graphite : $pipes ? "#c4c4c4" : "#e2e2e2"}]
        if {$b-$a > 35} {
            $c create text [expr {($a+$b)/2}] 12 -text "[midiNoteName $start] · $pipes" \
                -fill [expr {$current ? "white" : "#303030"}] -font {TkDefaultFont 8}
        }
        incr index
    }
}
proc stopOverviewClick {x} {
    set n [expr {min(127, max(0, int($x*128/max(1, [winfo width .tabs.stop.breaks.overview]))))}]
    set index 0
    foreach start [stopSectionStarts] {if {$start <= $n} {set at $index}; incr index}
    switchStopSection $at
}
proc stopAddVoice {} {
    if {![llength [$::voices selection]]} {error "Select an imported voice on the left"}
    set id [voiceId]
    set used [lmap row [studio stop_ranks $::stopSection] {lindex $row 0}]
    if {$id in $used && [tk_messageBox -type yesno -icon question -title "Duplicate pipe" \
            -message "Add another independent pipe using this same voice?"] ne "yes"} {return}
    if {![commitStopLevels]} {return}
    safe add_rank $::stopSection $id 1 0
    stopEdited
    $::ranks selection set [expr {[llength [$::ranks children {}]]-1}]
}
proc stopRemoveRank {} {
    set rank [stopSelectedRank]
    if {$rank < 0} {error "Select a pipe on the right first"}
    if {![commitStopLevels]} {return}
    safe remove_rank $::stopSection $rank
    stopEdited
}
proc stopMoveRank {step} {
    set rank [stopSelectedRank]
    if {$rank < 0} {return}
    set count [llength [$::ranks children {}]]
    set to [expr {$rank+$step}]
    if {$to < 0 || $to >= $count || ![commitStopLevels]} {return}
    stopOp move $::stopSection $rank $step
    $::ranks selection set $to
}
proc stopRankChanged {} {
    if {[llength $::stopLevelsLoaded] && [lindex $::stopLevelsLoaded 1] != [stopSelectedRank]} {
        set keep [stopSelectedRank]
        if {![commitStopLevels]} {return}
        if {$keep >= 0 && $keep < [llength [$::ranks children {}]]} {$::ranks selection set $keep}
    }
    loadStopLevels
}
proc stopQuickGain {action} {
    if {![commitStopLevels]} {return}
    quickRankGain $action
}
proc stopResetKey {} {
    if {![commitStopLevels]} {return}
    stopOp key_gain $::stopSection [selected $::ranks] $::selectedNote 0
}
proc applyStopDecay {} {
    if {![commitStopLevels]} {return}
    set span [expr {[string match Half* $::stopDecaySpan] ? 6 : 12}]
    stopOp decay $::stopSection [selected $::ranks] $::selectedNote [string map {, .} $::stopDecayDb] $span
}
proc applyStopDivision {} {
    if {[catch {safe stop_set_division $::stopDivision}]} {refreshStop; return}
    stopEdited
}
proc commitStopName {} {
    if {$::stopName ne [fieldLookup stop /name]} {safe stop_set_name $::stopName}
}
proc fineTuningDialog {} {
    set rank [stopSelectedRank]
    if {$rank < 0} {error "Select a pipe on the right first"}
    if {![commitStopLevels]} {return}
    set row [$::ranks item $rank -values]
    dialog .fine "Fine tuning / unison" 470x300
    set f [ttk::frame .fine.f -padding 12]; pack $f -fill both -expand 1
    ttk::label $f.name -text [lindex $row 0] -font {TkDefaultFont 11 bold}; pack $f.name -anchor w
    ttk::label $f.help -text "Pitch offset (cents), -50 to +50. Footage and voice bank stay unchanged."
    pack $f.help -anchor w -pady 6
    set ::fineCents [string trimleft [lindex $row 2] +]
    ttk::frame $f.row; pack $f.row -fill x
    ttk::spinbox $f.row.value -from -50 -to 50 -increment .1 -textvariable ::fineCents -width 12
    ttk::button $f.row.apply -text Apply -style Primary.TButton -command {applyFineTuning $::fineCents}
    ttk::button $f.row.reset -text "Reset to 0" -command {applyFineTuning 0}
    pack $f.row.value $f.row.apply $f.row.reset -side left -padx {0 4}
    bind $f.row.value <Return> {applyFineTuning $::fineCents}
    ttk::label $f.target -text "[midiNoteName $::selectedNote]: [lindex $row 5]"
    pack $f.target -anchor w -pady {4 0}
    ttk::separator $f.sep; pack $f.sep -fill x -pady 10
    ttk::label $f.spreadHelp -text "Spread the pipes of the same nominal footage (overwrites their offsets)." -wraplength 440
    pack $f.spreadHelp -anchor w
    set ::fineSpacing 4.00
    ttk::frame $f.spread; pack $f.spread -fill x -pady 4
    ttk::label $f.spread.label -text "Spacing (cents)"
    ttk::entry $f.spread.value -textvariable ::fineSpacing -width 8
    ttk::button $f.spread.apply -text "Spread unisons" -command {
        stopOp spread $::stopSection [selected $::ranks] [string map {, .} $::fineSpacing]; destroy .fine}
    pack $f.spread.label $f.spread.value $f.spread.apply -side left -padx {0 5}
    ttk::label $f.example -text "Example: 4 cents spacing → -2 / +2 for two pipes."; pack $f.example -anchor w
    ttk::button $f.cancel -text Cancel -command {destroy .fine}; pack $f.cancel -anchor e -pady {8 0}
    bind .fine <Escape> {destroy .fine}
    grab set .fine; focus $f.row.value
}
proc applyFineTuning {cents} {
    if {[catch {safe stop_set_detune $::stopSection [selected $::ranks] [string map {, .} $cents]}]} {return}
    destroy .fine
    stopEdited
}

# Organ workspace, as in the Python Organ Builder: name, room summary, registration with
# the stop levels, and the instrument settings below it.
proc refreshOrgan {} {
    fill $::registration [studio organ_rows]
    set ds [studio organ_divisions]
    set o .tabs.organ
    $o.footer.division configure -values $ds
    $o.registration.actions.assign configure -values $ds
    if {$::division ni $ds} {set ::division [lindex $ds 0]}
    set ::organName [fieldLookup organ /name]
    set ::organMasterDb [studio organ_master]
    set ::organSummary [studio organ_summary]
    organStopSelected
    paintKeyboard
}
proc organStopSelected {} {
    set s [$::registration selection]
    set ::assignDivision [expr {[llength $s] ? [lindex [$::registration item [lindex $s 0] -values] 2] : ""}]
}
proc commitOrganName {} {
    if {$::organName ne [fieldLookup organ /name]} {
        if {[catch {safe organ_set_name $::organName}]} {set ::organName [fieldLookup organ /name]; return}
        set ::organSummary [studio organ_summary]
    }
}
proc commitOrganMaster {} {
    if {[string trim $::organMasterDb] eq [studio organ_master]} {return}
    if {[catch {safe organ_set_master $::organMasterDb}]} {set ::organMasterDb [studio organ_master]; return}
    invalidate
    refreshOrgan
}
proc assignOrganStop {} {
    if {![llength [$::registration selection]] || $::assignDivision eq ""} {return}
    set row [selected $::registration]
    safe assign_stop $row $::assignDivision
    invalidate
    refreshOrgan
    $::registration selection set $row
}
proc compassDialog {} {
    set division $::division
    lassign [studio organ_compass $division] ::compassLow ::compassHigh
    dialog .compass "Division compass" 360x160
    set f [ttk::frame .compass.f -padding 10]; pack $f -fill both -expand 1
    ttk::label $f.title -text "Compass of $division" -style Section.TLabel
    grid $f.title -row 0 -column 0 -columnspan 2 -sticky w
    ttk::label $f.lowLabel -text "Lowest MIDI key (0\u2013127)"
    ttk::spinbox $f.low -from 0 -to 127 -textvariable ::compassLow -width 6
    ttk::label $f.highLabel -text "Highest MIDI key (0\u2013127)"
    ttk::spinbox $f.high -from 0 -to 127 -textvariable ::compassHigh -width 6
    grid $f.lowLabel $f.low -sticky w -pady 2
    grid $f.highLabel $f.high -sticky w -pady 2
    ttk::frame $f.buttons; grid $f.buttons -row 3 -column 0 -columnspan 2 -sticky e -pady {8 0}
    ttk::button $f.buttons.apply -text Apply -style Primary.TButton -command [list applyCompass $division]
    ttk::button $f.buttons.cancel -text Cancel -command {destroy .compass}
    pack $f.buttons.apply $f.buttons.cancel -side left -padx 3
    grab set .compass
}
proc applyCompass {division} {
    if {[catch {safe fields_apply organ /compasses/$division/0 $::compassLow /compasses/$division/1 $::compassHigh}]} {return}
    destroy .compass
    invalidate
    refreshOrgan
}

# Church acoustics, as in the Python Studio (organ_editor.py): source zones and listener,
# decay and room, advanced microphone controls and the late engine. Zone edits apply at
# once; the room fields and the late engine apply together with "Apply layout".
proc acousticsFields {path} {
    set values [dict create]
    foreach row [studio fields organ $path] {
        lassign $row field type value
        dict set values [string range $field [string length $path]+1 end] $value
    }
    return $values
}
proc acousticsZones {} {
    set zones [dict create]
    foreach row [studio fields organ /acoustics/zones] {
        lassign $row path type value
        set parts [split $path /]
        if {[llength $parts] == 5} {dict set zones [lindex $parts 3] [lindex $parts 4] $value}
    }
    return $zones
}
proc dbText {gain} {
    if {$gain <= 0} {return -inf}
    return [format %.12g [expr {20*log10($gain)}]]
}
proc dbGain {text} {
    set text [string map {, .} [string trim $text]]
    if {$text eq "-inf"} {return 0}
    if {![string is double -strict $text]} {error "Enter a level in dB"}
    return [expr {pow(10, $text/20.)}]
}
# Room fields: key, label, kind (number, db, wet, pattern).
set ::acousticsRoomFields {
    width Width number depth Depth number height Height number
    wet {Wet amplitude (dB)} wet output_db {Output (dB)} number
    early_gain {Early level (dB)} db late_gain {Late level (dB)} db
    wall_absorption {Wall absorption} number floor_absorption {Floor absorption} number
    ceiling_absorption {Ceiling absorption} number predelay {Extra predelay (ms)} number
    mx {X (0–1)} number my {Y (0–1)} number mz {Height (m)} number spacing {Mic spacing (m)} number
    stereo {Late field stereo width} number dry_delay_scale {Dry distance scale} number
    dry_delay_ms {Extra dry delay (ms)} number pair_angle {Pair rotation (°)} number
    angle_l {Left direction (°)} number angle_r {Right direction (°)} number
    mic_l {Left pattern} pattern mic_r {Right pattern} pattern
}
proc acousticsText {kind value} {
    switch -- $kind {
        db {return [dbText $value]}
        wet {return [dbText [expr {sin($value*acos(-1)/2)}]]}
        default {return $value}
    }
}
proc acousticsValue {kind text} {
    switch -- $kind {
        db {return [dbGain $text]}
        wet {
            set gain [dbGain $text]
            if {$gain > 1} {error "Wet amplitude: 0 dB at most"}
            return [expr {2*asin($gain)/acos(-1)}]
        }
        pattern {return $text}
        default {
            set text [string map {, .} [string trim $text]]
            if {![string is double -strict $text]} {error "Enter a number"}
            return $text
        }
    }
}
proc acousticsDialog {} {
    dialog .acoustics "VibeVerb — Church and source zones" 950x700
    wm minsize .acoustics 640 460
    set base [ttk::frame .acoustics.base -padding 10]; pack $base -fill both -expand 1
    ttk::frame $base.top; pack $base.top -fill x -pady {0 8}
    ttk::label $base.top.title -text "Church acoustics" -style Section.TLabel; pack $base.top.title -side left
    set ::acousticsPresetPaths [dict create]
    set folder [lindex [initialDirectory presets reverb] 1]
    if {$folder ne ""} {
        foreach path [lsort -dictionary [glob -nocomplain -directory $folder *.organ.json]] {
            dict set ::acousticsPresetPaths [string range [file tail $path] 0 end-11] $path
        }
    }
    set ::acousticsPreset ""
    catch {set ::acousticsPreset [fieldLookup organ /acoustics/preset]}
    ttk::button $base.top.load -text "Load preset" -command loadAcousticsPreset; pack $base.top.load -side right
    ttk::combobox $base.top.preset -textvariable ::acousticsPreset -state readonly -width 30 \
        -values [dict keys $::acousticsPresetPaths]
    pack $base.top.preset -side right -fill x -expand 1 -padx 8
    ttk::frame $base.bottom; pack $base.bottom -side bottom -fill x -pady {8 0}
    ttk::button $base.bottom.cancel -text Cancel -command {destroy .acoustics}; pack $base.bottom.cancel -side right
    ttk::button $base.bottom.apply -text "Apply layout" -style Primary.TButton -command applyAcoustics
    pack $base.bottom.apply -side right -padx 8
    ttk::label $base.bottom.note -text "Shared room • one common late network" -style Section.TLabel
    pack $base.bottom.note -side left
    set tabs [ttk::notebook $base.tabs]; pack $tabs -fill both -expand 1
    foreach {id title} {space {Source zones & listener} decay {Decay & room} advanced Advanced late {Late reverberation}} {
        $tabs add [ttk::frame $tabs.$id -padding 8] -text $title
    }
    array unset ::acousticsText
    array unset ::acousticsLoaded
    set ::acousticsRoom [acousticsFields /acoustics/room]
    buildAcousticsSpace $tabs.space
    buildAcousticsDecay $tabs.decay
    buildAcousticsAdvanced $tabs.advanced
    buildLateEngine $tabs.late
    refreshAcousticsZones
    grab set .acoustics
}
proc acousticsField {parent row column key} {
    foreach {name label kind} $::acousticsRoomFields {if {$name eq $key} break}
    set value [acousticsText $kind [dict get $::acousticsRoom $key]]
    set ::acousticsText($key) $value
    set ::acousticsLoaded($key) $value
    ttk::label $parent.l$key -text $label
    if {$kind eq "pattern"} {
        ttk::combobox $parent.e$key -textvariable ::acousticsText($key) -state readonly -width 16 \
            -values {Omni Cardioid {Wide cardioid} Supercardioid Hypercardioid {Figure 8}}
    } else {
        ttk::entry $parent.e$key -textvariable ::acousticsText($key) -width 16
    }
    grid $parent.l$key -row $row -column $column -sticky w -padx 4 -pady 3
    grid $parent.e$key -row $row -column [expr {$column+1}] -sticky ew -padx 4 -pady 3
}
proc buildAcousticsSpace {f} {
    set left [ttk::frame $f.left]; pack $left -side left -fill both -expand 1
    set right [ttk::frame $f.right]; pack $right -side right -fill y -padx {10 0}
    ttk::frame $left.stereo; pack $left.stereo -side bottom -fill x -pady {0 4}
    ttk::label $left.stereo.label -text "Global stereo width (%)"; pack $left.stereo.label -side left -padx {4 8}
    set ::acousticsText(stereo_width) [fieldLookup organ /acoustics/stereo_width]
    set ::acousticsLoaded(stereo_width) $::acousticsText(stereo_width)
    ttk::entry $left.stereo.value -textvariable ::acousticsText(stereo_width) -width 8; pack $left.stereo.value -side left
    set listener [ttk::labelframe $left.listener -text "Common stereo listener" -padding 4]
    pack $listener -side bottom -fill x -pady 4
    set i 0
    foreach key {mx my mz spacing} {acousticsField $listener [expr {$i/2}] [expr {2*($i%2)}] $key; incr i}
    ttk::label $left.hint -wraplength 420 -text "C and C-sharp alternate by key. Y increases away from the main-case wall. Select a zone, then click the plan to move it."
    pack $left.hint -side bottom -anchor w -pady 5
    canvas $left.plan -width 320 -height 290 -background $::surface -highlightthickness 1 -highlightbackground $::rule
    pack $left.plan -side top -fill both -expand 1
    bind $left.plan <Configure> drawAcousticsPlan
    bind $left.plan <Button-1> {moveAcousticsZone %x %y}
    set ::acousticsPlan $left.plan
    set ::acousticsZoneTable [table $right zones {name xyz gain} {155 115 50} 5 {Zone {X / Y / Z (m)} dB}]
    bind $::acousticsZoneTable <<TreeviewSelect>> loadAcousticsZone
    set edit [ttk::labelframe $right.edit -text "Selected source" -padding 5]; pack $edit -fill x -pady 5
    set row 0
    foreach {key label} {id {Zone ID} name Name x {X (m)} y {Y (m)} z {Height (m)} gain_db {Gain (dB)} stereo_width {Zone stereo width (%)} source_width {Chest width (m, empty = auto)}} {
        ttk::label $edit.l$key -text $label
        ttk::entry $edit.e$key -textvariable ::acousticsZone($key) -width 23
        grid $edit.l$key -row $row -column 0 -sticky w
        grid $edit.e$key -row $row -column 1 -sticky ew -pady 2
        incr row
    }
    $edit.eid state readonly
    ttk::label $edit.llayout -text "Pipe layout"
    ttk::combobox $edit.elayout -textvariable ::acousticsZone(pipe_layout) -state readonly -width 21 \
        -values {Centered Chromatic {Reverse chromatic} {C / C-sharp sides} Symmetrical Custom}
    grid $edit.llayout -row $row -column 0 -sticky w
    grid $edit.elayout -row $row -column 1 -sticky ew -pady 2
    ttk::button $edit.positions -text "Edit pipe positions and ranks" -command {
        set i [selected $::acousticsZoneTable]; organOp custom_positions $i
        fieldsDialog organ /acoustics/zones/$i/pipe_positions {Individual pipe positions}}
    grid $edit.positions -row [incr row] -column 0 -columnspan 2 -sticky w -pady 2
    ttk::frame $right.buttons; pack $right.buttons -fill x
    button $right.buttons apply "Apply source" applyAcousticsZone
    button $right.buttons add "Add pair…" {askValue "Add division" "Division identifier (a C / C-sharp pair of zones)" solo addAcousticsPair}
    button $right.buttons remove "Remove pair" removeAcousticsPair
}
proc buildAcousticsDecay {f} {
    set room [ttk::labelframe $f.room -text "Rectangular room (metres)" -padding 6]; pack $room -fill x
    set i 0
    foreach key {width depth height} {acousticsField $room 0 [expr {2*$i}] $key; incr i}
    set bands [ttk::labelframe $f.bands -text "Octave-band late field targets" -padding 6]; pack $bands -fill x -pady 8
    ttk::label $bands.rt -text "RT60 (s)"; grid $bands.rt -row 1 -column 0 -sticky w
    ttk::label $bands.gain -text "Gain (dB)"; grid $bands.gain -row 2 -column 0 -sticky w
    set column 1
    foreach hz {63 125 250 500 1000 2000 4000 8000} band {0 1 2 3 4 5 6 7} {
        ttk::label $bands.h$band -text "$hz Hz"; grid $bands.h$band -row 0 -column $column -padx 3
        foreach {key row} {rt60_bands 1 band_gain_db 2} {
            set name $key/$band
            set ::acousticsText($name) [dict get $::acousticsRoom $name]
            set ::acousticsLoaded($name) $::acousticsText($name)
            ttk::entry $bands.e[string map {/ _} $name] -textvariable ::acousticsText($name) -width 7
            grid $bands.e[string map {/ _} $name] -row $row -column $column -padx 3 -pady 4
        }
        incr column
    }
    set mix [ttk::labelframe $f.mix -text "Mix & reflections" -padding 6]; pack $mix -fill x
    set i 0
    foreach key {wet output_db early_gain late_gain wall_absorption floor_absorption ceiling_absorption predelay} {
        acousticsField $mix [expr {$i/2}] [expr {2*($i%2)}] $key; incr i
    }
    ttk::label $f.note -wraplength 750 -text "RT60 targets are the T30 of the late field, with one volume or with coupled volumes."
    pack $f.note -anchor w -pady 8
}
proc buildAcousticsAdvanced {f} {
    set fr [ttk::labelframe $f.mic -text "Stereo and microphone controls" -padding 8]; pack $fr -fill x
    set i 0
    foreach key {stereo dry_delay_scale dry_delay_ms pair_angle angle_l angle_r mic_l mic_r} {
        acousticsField $fr [expr {$i/2}] [expr {2*($i%2)}] $key; incr i
    }
}
proc refreshAcousticsZones {} {
    if {![winfo exists .acoustics]} {return}
    set ::acousticsZones [acousticsZones]
    set keep [expr {[llength [$::acousticsZoneTable selection]] ? [selected $::acousticsZoneTable] : 0}]
    set rows {}
    dict for {index zone} $::acousticsZones {
        lappend rows [list [dict get $zone name] \
            [format "%.1f / %.1f / %.1f" [dict get $zone x] [dict get $zone y] [dict get $zone z]] \
            [format %.1f [dict get $zone gain_db]]]
    }
    fill $::acousticsZoneTable $rows
    if {$keep >= [llength $rows]} {set keep 0}
    if {[llength $rows]} {$::acousticsZoneTable selection set $keep; $::acousticsZoneTable see $keep}
    loadAcousticsZone
    drawAcousticsPlan
}
proc loadAcousticsZone {} {
    if {![llength [$::acousticsZoneTable selection]]} {return}
    set zone [dict get $::acousticsZones [selected $::acousticsZoneTable]]
    foreach key {id name x y z gain_db stereo_width} {set ::acousticsZone($key) [dict get $zone $key]}
    set ::acousticsZone(source_width) [studio zone_source_width [selected $::acousticsZoneTable]]
    set ::acousticsZone(pipe_layout) [expr {[dict exists $zone pipe_layout] ? [dict get $zone pipe_layout] : "Centered"}]
    drawAcousticsPlan
}
proc applyAcousticsZone {} {
    set i [selected $::acousticsZoneTable]
    set pairs {}
    foreach key {name x y z gain_db stereo_width pipe_layout} {
        lappend pairs /acoustics/zones/$i/$key [string map {, .} $::acousticsZone($key)]
    }
    if {[catch {safe fields_apply organ {*}$pairs}]} {return}
    if {[catch {safe zone_source_width $i [string map {, .} [string trim $::acousticsZone(source_width)]]}]} {return}
    invalidate; refreshOrgan; refreshAcousticsZones
}
proc addAcousticsPair {division} {
    organOp add_division $division
    set ::acousticsRoom [acousticsFields /acoustics/room]
    refreshAcousticsZones
}
proc removeAcousticsPair {} {
    set division [regsub {_c(s)?$} $::acousticsZone(id) {}]
    if {[tk_messageBox -type yesno -icon question -title "Remove pair" -message "Remove the division $division and its two zones?"] ne "yes"} {return}
    organOp remove_division $division
    refreshAcousticsZones
}
proc drawAcousticsPlan {} {
    if {![info exists ::acousticsPlan] || ![winfo exists $::acousticsPlan]} {return}
    set c $::acousticsPlan
    $c delete all
    set margin 14
    set width [expr {max(1, [winfo width $c] - 2*$margin)}]
    set height [expr {max(1, [winfo height $c] - 2*$margin)}]
    set roomWidth [dict get $::acousticsRoom width]; set roomDepth [dict get $::acousticsRoom depth]
    set scale [expr {min($width/double($roomWidth), $height/double($roomDepth))}]
    set ::acousticsPlanGeometry [list $margin $scale $roomWidth $roomDepth]
    $c create rectangle $margin $margin [expr {$margin+$roomWidth*$scale}] [expr {$margin+$roomDepth*$scale}] -outline $::rule
    set selected [expr {[llength [$::acousticsZoneTable selection]] ? [selected $::acousticsZoneTable] : -1}]
    dict for {index zone} $::acousticsZones {
        set x [expr {$margin + [dict get $zone x]*$scale}]
        set y [expr {$margin + [dict get $zone y]*$scale}]
        set on [expr {$index == $selected}]
        $c create oval [expr {$x-5}] [expr {$y-5}] [expr {$x+5}] [expr {$y+5}] \
            -fill [expr {$on ? $::graphite : "#a6a6a6"}] -outline {}
        $c create text $x [expr {$index % 2 ? $y+13 : $y-13}] -text [dict get $zone name] -fill [expr {$on ? $::ink : $::muted}] -font {TkDefaultFont 8}
    }
    set mx [expr {$margin + [dict get $::acousticsRoom mx]*$roomWidth*$scale}]
    set my [expr {$margin + [dict get $::acousticsRoom my]*$roomDepth*$scale}]
    $c create rectangle [expr {$mx-4}] [expr {$my-4}] [expr {$mx+4}] [expr {$my+4}] -outline $::ink
    $c create text $mx [expr {$my+12}] -text Listener -fill $::ink -font {TkDefaultFont 8}
}
proc moveAcousticsZone {x y} {
    if {![llength [$::acousticsZoneTable selection]]} {return}
    lassign $::acousticsPlanGeometry margin scale roomWidth roomDepth
    set i [selected $::acousticsZoneTable]
    set x [expr {max(.05, min($roomWidth-.05, ($x-$margin)/$scale))}]
    set y [expr {max(.05, min($roomDepth-.05, ($y-$margin)/$scale))}]
    if {[catch {safe fields_apply organ /acoustics/zones/$i/x [format %.2f $x] /acoustics/zones/$i/y [format %.2f $y]}]} {return}
    invalidate; refreshAcousticsZones
}
proc loadAcousticsPreset {} {
    if {![dict exists $::acousticsPresetPaths $::acousticsPreset]} {return}
    organOp preset [dict get $::acousticsPresetPaths $::acousticsPreset]
    destroy .acoustics
    acousticsDialog
    set ::status "Room preset loaded: $::acousticsPreset"
}
proc applyAcoustics {} {
    set pairs {}
    if {[catch {
        foreach name [array names ::acousticsText] {
            if {$::acousticsText($name) eq $::acousticsLoaded($name)} continue
            if {$name eq "stereo_width"} {
                lappend pairs /acoustics/stereo_width [acousticsValue number $::acousticsText($name)]
                continue
            }
            set kind number
            foreach {key label k} $::acousticsRoomFields {if {$key eq $name} {set kind $k}}
            lappend pairs /acoustics/room/$name [acousticsValue $kind $::acousticsText($name)]
        }
    } message]} {
        tk_messageBox -icon error -title "Church acoustics" -message $message -parent .acoustics
        return
    }
    if {[llength $pairs] && [catch {safe fields_apply organ {*}$pairs}]} {return}
    if {![applyLateEngine]} {return}
    destroy .acoustics
    refreshOrgan
    set ::status "Acoustics updated"
}
