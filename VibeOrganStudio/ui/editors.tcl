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

# Keep the display order aligned with python/parameter_layout.py. The bank's
# parameter array remains in schema order and edits are addressed by name.
proc voiceParameterGroups {kind} {
    set harmonics {harmonic2Gain harmonic3Gain harmonic4Gain harmonic5Gain
                   harmonic6Gain harmonic7Gain harmonic8Gain}
    if {$kind eq "flue"} {
        return [list \
            {Main voicing} {outputLevel pressure boreDiameter boreTaper jetRatio
                            driveAmt loopBoost lossRatio jetBias radiationCutoff closed} \
            {Radiation harmonic voicing (dB)} $harmonics \
            {Pitch and acoustic delays} {lengthRatio lengthOffset jetOffset} \
            {Attack, release and breath} {windAttack windRelease windSustain windDecay
                                          noiseAttack noiseSustain chiffAttack chiffDecay chiffRelease} \
            {Advanced filters and coupling} {lossMaxCutoff excCutoff feedbackHighpassRatio
                                             feedbackScale excitationScale outputHighpass}]
    }
    return [list \
        {Main voicing} {outputLevel pressure boreDiameter boreTaper reedGap reedCurvature
                        reedDamping aeroGain coupling radiationCutoff directMix} \
        {Radiation harmonic voicing (dB)} $harmonics \
        {Pitch and acoustic delays} {reedRatio reedOffset lengthRatio lengthOffset} \
        {Attack, release and breath} {windAttack windRelease noiseLevel flowGain} \
        {Advanced mechanics and losses} {reedStiffness contactStiffness contactDamping
                                         reflection lossRatio}]
}

proc buildVoiceParameters {parent} {
    set ::voiceParameterCanvas $parent.c
    canvas $parent.c -highlightthickness 0 -background $::paper -height 160 -yscrollincrement 12
    ttk::scrollbar $parent.scroll -orient vertical -command [list $parent.c yview]
    $parent.c configure -yscrollcommand [list $parent.scroll set]
    pack $parent.scroll -side right -fill y
    pack $parent.c -side left -fill both -expand 1 -padx 4
    set ::voiceParameterForm [ttk::frame $parent.c.form]
    grid columnconfigure $::voiceParameterForm 0 -weight 1
    $parent.c create window 0 0 -anchor nw -window $::voiceParameterForm -tags form
    bind $parent.c <Configure> [list $parent.c itemconfigure form -width %w]
    bind $::voiceParameterForm <Configure> [list resizeVoiceParameters $parent.c]
    bindVoiceParameterScroll $parent.c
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

proc addVoiceParameter {name row} {
    set form $::voiceParameterForm
    set label [string totitle [regsub -all {([a-z0-9])([A-Z])} $name {\1 \2}]]
    if {$name eq "closed"} {set label "Closed pipe (0 or 1)"}
    ttk::label $form.label$name -text $label
    ttk::entry $form.entry$name -textvariable ::voiceParameterText($name) -width 18
    grid $form.label$name -row $row -column 0 -sticky w -padx 6
    grid $form.entry$name -row $row -column 2 -padx {8 12}
    bind $form.entry$name <Return> [list commitVoiceParameter $name]
    bind $form.entry$name <Escape> [list restoreVoiceParameter $name]
    lassign [studio voice_bounds $name] lo hi
    set ::voiceParameterBounds($name) [list $lo $hi]

    if {$name eq "closed"} {
        ttk::checkbutton $form.knob$name -variable ::voiceParameterDial($name) \
            -command [list commitVoiceDial $name]
    } else {
        set knob [canvas $form.knob$name -width 36 -height 36 -background $::paper \
            -highlightthickness 1 -highlightbackground $::paper -highlightcolor $::focus -takefocus 1]
        $knob create oval 5 5 31 31 -fill #e4e4e4 -outline #737373
        $knob create line 18 18 18 8 -width 2 -fill $::ink -tags indicator
        bind $knob <ButtonPress-1> [list beginVoiceDial $name %W %Y]
        bind $knob <B1-Motion> [list dragVoiceDial $name %Y]
        bind $knob <ButtonRelease-1> [list endVoiceDial $name]
        foreach {key direction} {Left -1 Down -1 Right 1 Up 1} {
            bind $knob <$key> [list stepVoiceDial $name $direction]
        }
    }
    grid $form.knob$name -row $row -column 1
    foreach widget [list $form.label$name $form.knob$name $form.entry$name] {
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
    set ::voiceDialDrag {}
    if {![info exists ::voiceParameterKind] || $::voiceParameterKind ne $kind} {
        foreach widget [winfo children $::voiceParameterForm] {destroy $widget}
        array unset ::voiceParameterText
        array unset ::voiceParameterDial
        array unset ::voiceParameterBounds
        set ::voiceParameterKind $kind
        set row 0
        foreach {heading names} [voiceParameterGroups $kind] {
            set label [ttk::label $::voiceParameterForm.group$row -text $heading -style Section.TLabel]
            grid $label -row $row -column 0 -columnspan 3 -sticky ew
            bindVoiceParameterScroll $label
            foreach name $names {
                incr row
                addVoiceParameter $name $row
            }
            incr row
        }
        addVoiceCharacterRows $row
        $::voiceParameterCanvas yview moveto 0
    }
    set ::voiceParameterValues $values
    foreach name [dict keys $values] {restoreVoiceParameter $name}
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
    foot_pressure_rise {Foot pressure rise (ms)}
    mouth_loss {Mouth loss (1 / alpha_vc^2)}
    turbulence {Jet turbulence (0 to 1)}
}
set ::voiceCharacterSections {
    {Pipe character (whole voice)} {formant_hz formant_slope formant_gain_db formant_q
        wander_depth wander_rate_hz wind_sensitivity wind_pitch_cents chiff_db chiff_periods
        chiff_spread_db fundamental_lock}
    {Air jet (jet drive, whole voice)} {jet_drive mouth_width cut_up cut_up_slope jet_height
        speaking_mode node_hole}
    {Air jet, advanced} {labium_offset jet_convection jet_growth foot_pressure_rise mouth_loss
        turbulence}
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
    foot_pressure_rise "Time constant of the pipe foot filling through the toe hole when the pallet opens: a few ms with an open toe, tens of ms with a closed-in toe (gentler, slower speech). The release follows the voice's wind envelope (Wind release).$jetOnly" \
    mouth_loss "Nonlinear loss of the flow through the mouth (vena contracta), 1 / alpha_vc^2 with the discharge coefficient alpha_vc: about 0.6 for sharp edges (2.8), towards 1 for rounded ones. It limits the amplitude and softens the tone.$jetOnly" \
    turbulence "Random fluctuation of the jet, heard only through the jet and the pipe. It can seed the oscillation and colours the attack, but adds no noise to the output.$jetOnly" \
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
    set ::voiceParameterText($name) $value
    setVoiceDial $name $value
}

proc setVoiceDial {name value} {
    if {$name eq "closed"} {
        set ::voiceParameterDial($name) [expr {int($value)}]
        return
    }
    set ::voiceParameterDial($name) $value
    lassign $::voiceParameterBounds($name) lo hi
    # The indicator sweeps 270 degrees, with the midpoint straight up.
    set angle [expr {(($value - $lo) / double($hi - $lo) - 0.5) * 1.5 * acos(-1)}]
    $::voiceParameterForm.knob$name coords indicator 18 18 \
        [expr {18 + 10 * sin($angle)}] [expr {18 - 10 * cos($angle)}]
}

proc commitVoiceParameter {name} {
    if {$::voiceNote ne $::voiceParameterNote} {
        restoreVoiceParameter $name
        refreshVoice
        return
    }
    set text [string trim $::voiceParameterText($name)]
    if {$text eq [dict get $::voiceParameterValues $name]} {return}
    if {[catch {safe voice_edit $::voiceParameterNote $name $text}]} {
        restoreVoiceParameter $name
        return
    }
    invalidate
    refreshVoice
}

proc commitVoiceDial {name} {
    set ::voiceParameterText($name) $::voiceParameterDial($name)
    commitVoiceParameter $name
}

proc beginVoiceDial {name widget y} {
    focus $widget
    set ::voiceDialDrag [list $name $y $::voiceParameterDial($name)]
}

proc dragVoiceDial {name y} {
    lassign $::voiceDialDrag active startY value
    if {$active ne $name} {return}
    lassign $::voiceParameterBounds($name) lo hi
    previewVoiceDial $name [expr {$value + ($startY - $y) * ($hi - $lo) / 160.0}]
}

proc previewVoiceDial {name value} {
    lassign $::voiceParameterBounds($name) lo hi
    set value [expr {max($lo, min($hi, $value))}]
    setVoiceDial $name $value
    set ::voiceParameterText($name) $value
}

proc endVoiceDial {name} {
    if {[lindex $::voiceDialDrag 0] ne $name} {return}
    set ::voiceDialDrag {}
    commitVoiceDial $name
}

proc stepVoiceDial {name direction} {
    lassign $::voiceParameterBounds($name) lo hi
    previewVoiceDial $name [expr {$::voiceParameterDial($name) + $direction * ($hi - $lo) / 100.0}]
    commitVoiceDial $name
}

proc initializeVoicePresets {combo} {
    set folder [file join [file dirname [info script]] factory-voices]
    if {![file isdirectory $folder]} {
        set folder [lindex [initialDirectory voices] 1]
    }
    set ::voicePresetRows {}
    if {$folder ne "" && ![catch {studio voice_catalogue $folder} rows]} {
        set ::voicePresetRows [lsort -dictionary -index 1 $rows]
    }
    set labels {}
    foreach row $::voicePresetRows {lappend labels [lindex $row 1]}
    $combo configure -values $labels
    if {![llength $labels]} {$combo configure -state disabled}
    bind $combo <<ComboboxSelected>> [list chooseVoicePreset $combo]
}

proc refreshVoicePreset {combo} {
    set kind [fieldLookup voice /type]
    set register [fieldLookup voice /register]
    set ratio [fieldLookup voice /frequency_multiplier]
    set index 0
    foreach row $::voicePresetRows {
        lassign $row presetKind presetRegister presetRatio
        if {$kind eq $presetKind && $register eq $presetRegister && $ratio == $presetRatio} {
            $combo current $index
            return
        }
        incr index
    }
    $combo set ""
}

proc chooseVoicePreset {combo} {
    set index [$combo current]
    if {$index < 0} {return}
    set path [lindex $::voicePresetRows $index 3]
    if {![confirmReplace voice]} {refreshVoicePreset $combo; return}
    safe new voice $path
    set ::checkoutVoice ""
    invalidate
    refreshVoice
}

proc voiceMore {} {
    dialog .voiceMore "Voice tools" 500x300
    foreach {id label cmd} {
        reset {Restore selected note} {safe voice_reset $::voiceNote; invalidate; refreshVoice}
        fast {Fast reference calibration} {destroy .voiceMore; tuneBank fast}
        extremes {Tune lowest and highest notes} {destroy .voiceMore; tuneBank extremes}
        refs {Choose reference notes} {voiceReferences}
        metadata {Register name and footage} {fieldsDialog voice /register {Register name}}
        ratio {Set frequency multiplier} footageDialog
        termination {Apply open / closed to entire bank} {if {[tk_messageBox -type yesno -message "Apply the selected pipe termination to all notes? Retune afterwards."] eq "yes"} {safe voice_termination $::voiceNote; invalidate; refreshVoice}}
    } {ttk::button .voiceMore.$id -text $label -command $cmd; pack .voiceMore.$id -fill x -padx 5 -pady 2}
}
proc stopOp {op args} {safe stop_operation $op {*}$args; invalidate; refreshStop}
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

proc windDialog {} {safe wind_init; dialog .wind "Wind supply" 480x170; ttk::button .wind.settings -text {Reservoir and division settings} -command {fieldsDialog organ /wind_supply {Wind supply}}; pack .wind.settings -fill x; ttk::button .wind.add -text {Add independent reservoir} -command {organOp reservoir_add}; pack .wind.add -fill x; ttk::label .wind.tip -text "Assign reservoir indices to divisions and set pressure, capacity, droop and recovery." -wraplength 450; pack .wind.tip}
proc organTools {} {
    dialog .organTools "Organ and acoustics" 510x350
    foreach {id label cmd} {
        room {Room, microphones, 8-band decay and absorption} {fieldsDialog organ /acoustics/room {Room settings}}
        late {Late reverberation (Architectural SDN)} lateEngineDialog
        preset {Load room preset} loadRoomPreset
        zones {Zone placement / pipe stereo} zoneDialog
        stereo {Global stereo width} {fieldsDialog organ /acoustics/stereo_width {Stereo width}}
        add {Add division (C / C-sharp zones)} {askValue "Add division" "Division identifier" solo {organOp add_division}}
        remove {Remove selected division} {if {[tk_messageBox -type yesno -message "Remove $::division?"] eq "yes"} {organOp remove_division $::division}}
        gain {Organ master gain (dB)} {askValue "Master gain" "Gain in dB" 0 {organOp gain}}
        name {Organ name} {fieldsDialog organ /name {Organ name}}
    } {ttk::button .organTools.$id -text $label -command $cmd; pack .organTools.$id -fill x -padx 5 -pady 2}
}
# Late reverberation (the Architectural SDN, the only engine): space and decay
# source, direct level, all-pass diffusion and air. Each continuous value has a slider and a
# synchronised entry. Diffusion values of -1 follow the selected space; the
# spaces and their defaults come from the C++ preset library (sdn_spaces).
array set ::sdnDecayNames {space {Space (calibrated decay and size)} room {Room (RT60 bands, scaled space)}}
set ::sdnDiffusionKeys {sdn_line_allpass sdn_output_allpass_stages sdn_output_allpass_gain sdn_output_allpass_scale}
proc lateEngineDialog {} {
    dialog .late "Late reverberation: Architectural SDN" 600x500
    set f [ttk::frame .late.form -padding 8]; pack $f -fill both -expand 1
    set ::sdnSpaceOrder {}
    foreach row [studio sdn_spaces] {
        lassign $row key name line stages gain scale
        set ::sdnSpaceNames($key) $name
        set ::sdnSpaceDiffusion($key) [list $line $stages $gain $scale]
        lappend ::sdnSpaceOrder $key
    }
    foreach row [studio room_options] {
        lassign $row name value lo hi integer
        set ::lateOption($name) $value
        set ::lateBounds($name) [list $lo $hi $integer]
    }
    set ::lateSpace $::sdnSpaceNames($::lateOption(sdn_space))
    set ::lateDecay $::sdnDecayNames($::lateOption(sdn_decay))
    ttk::label $f.spaceLabel -text {SDN space}
    ttk::combobox $f.space -textvariable ::lateSpace -state readonly -width 24         -values [lmap k $::sdnSpaceOrder {set ::sdnSpaceNames($k)}] -height 12
    bind $f.space <<ComboboxSelected>> lateDefaultsChanged
    ttk::label $f.decayLabel -text {SDN decay}
    ttk::combobox $f.decay -textvariable ::lateDecay -state readonly -width 34         -values [list $::sdnDecayNames(space) $::sdnDecayNames(room)]
    grid $f.spaceLabel -row 1 -column 0 -sticky w; grid $f.space -row 1 -column 1 -sticky w -pady 2
    grid $f.decayLabel -row 2 -column 0 -sticky w; grid $f.decay -row 2 -column 1 -columnspan 2 -sticky w -pady 2
    set direct $::lateOption(direct_gain)
    set ::lateOption(direct_gain) [expr {$direct > 0 ? 20 * log10($direct) : -80}]
    set ::lateBounds(direct_gain) {-24 12 0}
    set row 3
    foreach {name label} {direct_gain {Direct level (dB)}} {lateSlider $f [incr row] $name $label}
    set ::lateDefaults [expr {[lsearch -exact [lmap k $::sdnDiffusionKeys {expr {$::lateOption($k) < 0}}] 0] < 0}]
    ttk::checkbutton $f.defaults -text {Use the all-pass defaults of the selected space}         -variable ::lateDefaults -command lateDefaultsChanged
    grid $f.defaults -row [incr row] -column 0 -columnspan 3 -sticky w -pady {8 2}
    foreach {name label} {
        sdn_line_allpass {Line all-pass gain (0 = off)} sdn_output_allpass_stages {Output all-pass stages}
        sdn_output_allpass_gain {Output all-pass gain} sdn_output_allpass_scale {Output delay scale}
        air_temperature {Air temperature (°C)} air_humidity {Relative humidity (%)}
    } {
        if {$name eq "sdn_line_allpass" || $name eq "sdn_output_allpass_gain"} {set ::lateBounds($name) [list 0 0.9 0]}
        if {$name eq "sdn_output_allpass_stages"} {set ::lateBounds($name) [list 0 6 1]}
        if {$name eq "sdn_output_allpass_scale"} {set ::lateBounds($name) [list 0.25 3 0]}
        lateSlider $f [incr row] $name $label
    }
    lateDefaultsChanged
    ttk::label $f.tip -wraplength 560 -text "Space: the calibrated decay and size of the space, zones and microphones placed proportionally in it. Room: the room's RT60 bands, the space scaled to the room box. Chapels, churches and cathedrals couple their volumes through their arches; the listener's volume follows the decay. Gain bands apply at the output. Wet at 100 % removes the direct sound."
    grid $f.tip -row [incr row] -column 0 -columnspan 3 -sticky w -pady 6
    ttk::frame .late.buttons; pack .late.buttons -fill x -padx 8 -pady 4
    button .late.buttons apply {Apply} applyLateEngine
    button .late.buttons close Cancel {destroy .late}
    grab set .late
}
proc lateSlider {f row name label} {
    lassign $::lateBounds($name) lo hi integer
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
    lassign $::lateBounds($name) lo hi integer
    if {$integer} {return [expr {int(round($value))}]}
    return [format %.3g $value]
}
proc lateScaleMoved {name value} {set ::lateText($name) [lateFormat $name $value]}
proc lateTextEntered {name} {
    lassign $::lateBounds($name) lo hi integer
    if {![string is double -strict $::lateText($name)]} {set ::lateText($name) [lateFormat $name $::lateScale($name)]; return}
    set value [expr {max($lo, min($hi, $::lateText($name)))}]
    set ::lateScale($name) $value
    set ::lateText($name) [lateFormat $name $value]
}
proc lateSpaceKey {} {
    foreach {key label} [array get ::sdnSpaceNames] {if {$label eq $::lateSpace} {return $key}}
    return church_neutral
}
proc lateDefaultsChanged {} {
    set state [expr {$::lateDefaults ? "disabled" : "!disabled"}]
    foreach name $::sdnDiffusionKeys value $::sdnSpaceDiffusion([lateSpaceKey]) {
        .late.form.s$name state $state; .late.form.e$name state $state
        if {$::lateDefaults || $::lateOption($name) < 0} {
            set ::lateScale($name) $value; set ::lateText($name) [lateFormat $name $value]
        }
    }
}
proc applyLateEngine {} {
    foreach name [array names ::lateText] {lateTextEntered $name}
    set pairs [list sdn_space [lateSpaceKey] sdn_decay [expr {$::lateDecay eq $::sdnDecayNames(room) ? "room" : "space"}]]
    set db $::lateScale(direct_gain)
    lappend pairs direct_gain [expr {min(4.0, pow(10, $db / 20.0))}]
    foreach name $::sdnDiffusionKeys {lappend pairs $name [expr {$::lateDefaults ? -1 : $::lateScale($name)}]}
    foreach name {air_temperature air_humidity} {lappend pairs $name $::lateScale($name)}
    if {[catch {safe room_options_set {*}$pairs}]} {return}
    invalidate; refreshAll
    destroy .late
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
proc stopKeySelected {n} {set ::selectedNote $n; lassign [studio stop_mapping $n] sec rows; $::sections selection set $sec; $::sections see $sec; refreshRanks; set ::status "MIDI $n | [llength $rows] ranks | section [expr {$sec+1}]"}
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
proc clearScope {} {
    set ::scopeData {}; set ::scopeInfo {Start playback}; set ::scopeTuner {Tuner: —}
    if {[winfo exists .monitor.c]} {.monitor.c delete all}
    if {[winfo exists .tabs.voice.scope]} {.tabs.voice.scope delete live}
}
proc scopeNoteName {f} {
    set n [expr {round(69+12*log($f/440.)/log(2.))}]
    return "[lindex {C C# D D# E F F# G G# A A# B} [expr {($n%12+12)%12}]][expr {int(floor($n/12.))-1}]"
}
proc drawScope {} {
    if {![winfo exists .monitor.c]} {return}
    set c .monitor.c; $c delete all
    if {![llength $::scopeData]} {return}
    lassign $::scopeData peak left right dry positions span locked measured target hasDry settled
    if {$target>0 && $measured>0} {
        set cents [expr {1200*log($measured/$target)/log(2.)}]
        set ::scopeTuner [format {Tuner: %s | %.5f Hz | %+.2f cents relative to target} [scopeNoteName $measured] $measured $cents]
    } elseif {$target>0 && !$settled} {set ::scopeTuner {Tuner: settling…}} elseif {$target>0} {set ::scopeTuner {Tuner: signal unstable, non-periodic or too weak}} else {set ::scopeTuner {Tuner: single-note Voice Editor audition required}}
    if {$::scopeMode eq "Dry" && !$hasDry} {set ::scopeInfo {Dry signal unavailable for rendered MIDI preview}; return}
    if {[llength $positions]<2} {set ::scopeInfo {Collecting waveform…}; return}
    set w [winfo width $c]; set h [winfo height $c]; if {$w<60||$h<50} {return}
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
        $c create line $l $py $r $py -fill [expr {$fraction==0?"#626262":"#353535"}]
        $c create text [expr {$l-6}] $py -text [format %.2g [expr {$fraction*$axis}]] -anchor e -fill #c0c0c0
    }
    for {set i 0} {$i<4} {incr i} {
        set px [expr {$l+$i*($r-$l)/3.}]
        $c create line $px $t $px $b -fill #414141 -dash {3 4}
        $c create text $px [expr {$b+3}] -text [format %.3f [expr {$span*$i/3.}]] -anchor n -fill #c0c0c0
    }
    foreach trace $traces {
        lassign $trace values color label; set coords {}
        foreach x $positions y $values {lappend coords [expr {$l+$x*($r-$l)}] [expr {$t+(1-$y/$scale)*($b-$t)/2.}]}
        set dash {}; if {$label eq "R" && [llength $traces]==2} {set dash {4 3}}
        $c create line $coords -fill $color -width 1 -dash $dash -tags waveform
    }
    set pitch [expr {$locked?[format {%.2f Hz (dry pitch)} $measured]:"Unlocked — display span only"}]
    set db [expr {$actual>0?[format {%.1f} [expr {20*log10($actual)}]]:"-inf"}]
    set scaling [expr {$::scopeNormalize?"Normalized":"Absolute"}]
    set ::scopeInfo "$::scopeMode | $pitch | $scaling | actual peak: $db dBFS | time: ms"
    if {[llength $traces]==2} {append ::scopeInfo { | L: solid, R: dashed}}
}
proc drawVoiceMonitor {frame} {
    lassign $frame peak left right dry positions span locked measured target hasDry settled
    if {!$hasDry || [llength $positions] < 2} {return}
    set c .tabs.voice.scope
    set w [winfo width $c]; set h [winfo height $c]
    set peak 0.
    foreach y $dry {set peak [expr {max($peak,abs($y))}]}
    set scale [expr {max(1e-12,$peak)}]
    set xy {}
    foreach x $positions y $dry {
        lappend xy [expr {5+$x*($w-10)}] [expr {$h*.55-$h*.36*$y/$scale}]
    }
    $c delete all
    $c create line 0 [expr {$h*.55}] $w [expr {$h*.55}] -fill #575757 -tags live
    $c create line $xy -fill #ededed -tags live
    set label "Dry | [format %.2f $span] ms"
    if {$locked && $target > 0 && $measured > 0} {
        append label [format " | %.2f Hz | %+.2f cents" $measured [expr {1200*log($measured/$target)/log(2.)}]]
    }
    $c create text 5 5 -text $label -fill white -anchor nw -tags live
}
proc updateAudioMonitor {} {
    set active [winfo exists .monitor.c]
    set embedded [expr {$::audioReady && [currentWorkspace] eq "voice" && ([llength $::pressed] || [dict size $::midiHeld])}]
    if {[catch {studio audio_monitor [expr {$active || $embedded ? "waveform" : "meter"}]} a] || $a eq ""} {return}
    set peak [lindex $a 0]
    set ::meterText [expr {$peak>0?[format "Peak %.1f dBFS%s" [expr {20*log10($peak)}] [expr {$peak>1?" — clipping":""}]]:"Peak -inf dBFS"}]
    if {$active} {set ::scopeData $a; drawScope}
    if {$embedded} {drawVoiceMonitor $a}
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
