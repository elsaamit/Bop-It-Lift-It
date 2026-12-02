// Voice clips (files live in public/sounds)
const base = process.env.BASE_URL + 'sound_effects/'

const clips = {
  bicep:    base + 'Bicep Curl - Luke.m4a',
  hammer:   base + 'Hammer Curl - Ari.m4a',
  preacher: base + 'Preacher Curl - Ari.m4a',
  success:  base + 'Success-Sira.m4a',
  fail:     base + 'Wrong Curl - Fletcher.m4a',
  grip:     base + 'hold on the sensor better-josh.m4a',
  gameOver: base + 'Game Over pt 2 - alex.m4a'
}

// load every clip once so they play without delay
const audio = {}
for (const [name, src] of Object.entries(clips)) {
  audio[name] = new Audio(src)
  audio[name].preload = 'auto'
}

let current = null

// play a clip by name, stopping whatever was playing
export function playSound(name) {
  const clip = audio[name]
  if (!clip) return
  if (current) {
    current.pause()
    current.currentTime = 0
  }
  clip.currentTime = 0
  current = clip
  clip.play().catch(err => console.warn('Sound could not play:', name, err.message))
}