param([string]$TextFile,[string]$WaveFile)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Speech
$speech=New-Object System.Speech.Synthesis.SpeechSynthesizer
try {
    $voice=$speech.GetInstalledVoices() | Where-Object {$_.Enabled -and $_.VoiceInfo.Culture.TwoLetterISOLanguageName -eq 'fr'} | Select-Object -First 1
    if ($voice) {$speech.SelectVoice($voice.VoiceInfo.Name)}
    $speech.Rate=0
    $format=New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(24000,[System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen,[System.Speech.AudioFormat.AudioChannel]::Mono)
    $speech.SetOutputToWaveFile($WaveFile,$format)
    $speech.Speak([IO.File]::ReadAllText($TextFile))
} finally {$speech.Dispose()}
