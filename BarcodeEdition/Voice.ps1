param([string[]]$Only)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$speaker = New-Object System.Speech.Synthesis.SpeechSynthesizer
$cues = [ordered]@{
    qrseat = 'Face along the cockpit. Press Space as often as needed. When ready, select Use this reset.'
    qrtune = 'Use the panel arrows to line up your cockpit. When it looks right, select Cockpit aligned.'
    qra = 'Look at card A. Keep your head still until you hear the next instruction.'
    qrb = 'A captured. Look at card B and hold still.'
    qrmissinga = 'Still looking for A. Face the whole square and hold still.'
    qrmissingb = 'Still looking for B. Face the whole square and hold still.'
    qrreview = 'Both cards captured. Look forward. If the cockpit lines up, select Save alignment.'
    qrsaved = 'Barcode alignment saved. On your next flight, select Restore from cards.'
    qrface = 'Both cards read successfully. Face forward and hold still. Aligning now.'
    qrmismatch = 'The two cards disagree. Check their positions and retry.'
    qrunsteady = 'Could not get a steady card reading. Look at the whole square and retry.'
    qrforward = 'Could not confirm your forward position. Face along the cockpit and retry.'
    qrorigin = 'Your tracking reference changed. Retry from the cockpit.'
    qrinspect = 'Correction applied. Compare the virtual yoke and panel with your cockpit. Tell the panel how they look.'
    qrfailed = 'Calibration paused. The panel explains what to do next.'
    qroff = 'Offset recorded. You can retry the restore or start a fresh setup.'
    qrverified = 'Alignment confirmed. Enjoy your flight.'
    qrcancel = 'Calibration cancelled.'
    qrscan = 'Starting the Quest reader. Keep your headset on.'
    qrflying = 'Barcode alignment is ready.'
}
try {
    foreach ($cue in $cues.GetEnumerator()) {
        if ($Only -and $cue.Key -notin $Only) { continue }
        $path = Join-Path $PSScriptRoot "../BarcodePOC/android/voice/$($cue.Key).wav"
        $speaker.SetOutputToWaveFile([IO.Path]::GetFullPath($path))
        $speaker.Speak($cue.Value)
        $speaker.SetOutputToNull()
    }
} finally { $speaker.Dispose() }
