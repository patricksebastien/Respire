// The settings page, as it is sent to the browser (see web.h).
// It is one page with everything in it: no other files, nothing loaded from the internet.
//
// A field's name is the key of its setting in settings.h. The lowest and highest values
// written here only help while typing: settings.h is what decides.

const char webPage[] PROGMEM = R"RESPIRE(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Respire</title>
<style>
:root {
  color-scheme: light dark;
  --bg: #f3f2ee; --card: #ffffff; --text: #1d1d1b; --dim: #66665f; --line: #dcdbd5;
  --accent: #17756a; --on-accent: #ffffff; --bad: #b4431f; --bar: #e7e6e0;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #151514; --card: #21211f; --text: #ecebe6; --dim: #a09f98; --line: #3a3936;
    --accent: #55c2b2; --on-accent: #10201d; --bad: #f09a78; --bar: #2f2f2c;
  }
}
* { box-sizing: border-box; }
body { margin: 0; padding: 16px 16px 90px; background: var(--bg); color: var(--text);
       font: 16px/1.45 system-ui, sans-serif; }
main { max-width: 560px; margin: 0 auto; }
h1 { font-size: 1.5rem; margin: 0; }
h2 { font-size: 1.05rem; margin: 0 0 6px; }
p { margin: 8px 0; }
section { background: var(--card); border: 1px solid var(--line); border-radius: 10px;
          padding: 14px; margin-top: 14px; }
.note { color: var(--dim); font-size: .88rem; }
.bad { color: var(--bad); }
a { color: var(--accent); }
.meter { display: grid; grid-template-columns: 3.6em 1fr 3em; gap: 10px; align-items: center;
         margin: 7px 0; }
.meter b { text-align: right; font-variant-numeric: tabular-nums; }
.meter.off { opacity: .45; }
.meter.apart { margin-top: 16px; }
.meter.low .bar i { background: var(--bad); }
.meter.low b { color: var(--bad); }
[hidden] { display: none !important; }
.bar { height: 12px; background: var(--bar); border-radius: 6px; overflow: hidden; }
.bar i { display: block; height: 100%; width: 0; background: var(--accent); }
.bar.split { background: linear-gradient(90deg, var(--bar) calc(50% - 1px), var(--dim) 0, var(--dim) calc(50% + 1px), var(--bar) 0); }
.shape { width: 6.5em; }
.shape svg { display: block; width: 100%; height: 3.9em; background: var(--bg);
             border: 1px solid var(--line); border-radius: 6px; }
.shape path { fill: none; stroke: var(--accent); stroke-width: 2; stroke-linecap: round; }
.shape text { font-size: 11px; fill: var(--dim); }
.shape input { display: block; width: 100%; margin: 8px 0 0; accent-color: var(--accent); }
.field { display: grid; grid-template-columns: 1fr auto; gap: 6px 12px; align-items: center;
         padding: 10px 0; border-top: 1px solid var(--line); }
.field small { display: block; color: var(--dim); font-size: .82rem; line-height: 1.3; }
.field .use { grid-column: 1 / -1; justify-self: end; }
.field .row { grid-column: 1 / -1; display: flex; flex-wrap: wrap; gap: 8px; }
input[type=number], select { width: 6.5em; padding: 7px 8px; font: inherit; color: inherit;
         background: var(--bg); border: 1px solid var(--line); border-radius: 6px; }
select { width: auto; min-width: 6.5em; max-width: 100%; }   /* as wide as its longest choice */
input[type=checkbox] { width: 22px; height: 22px; accent-color: var(--accent); }
input:invalid, input.bad { border-color: var(--bad); outline: 1px solid var(--bad); }
button { font: inherit; padding: 7px 12px; color: inherit; background: var(--bg);
         border: 1px solid var(--line); border-radius: 6px; cursor: pointer; }
button:disabled { opacity: .5; }
.buttons { display: flex; flex-wrap: wrap; gap: 8px; padding-top: 10px;
           border-top: 1px solid var(--line); }
.modes { display: grid; grid-template-columns: repeat(2, 1fr); gap: 8px; padding: 4px 0 2px; }
@media (min-width: 520px) { .modes { grid-template-columns: repeat(4, 1fr); } }
.modes button { padding: 9px 6px; }
.modes button.on { font-weight: 600; color: var(--on-accent); background: var(--accent);
                   border-color: var(--accent); }
#savebar { position: fixed; left: 0; right: 0; bottom: 0; padding: 10px 16px;
           background: var(--card); border-top: 1px solid var(--line); }
#savebar div { max-width: 560px; margin: 0 auto; display: flex; gap: 12px; align-items: center;
               justify-content: space-between; }
#save { padding: 9px 22px; font-weight: 600; color: var(--on-accent); background: var(--accent);
        border-color: var(--accent); }
</style>
</head>
<body>
<main>

<header>
  <h1>Respire</h1>
  <p id="status" class="note">Connecting...</p>
</header>

<section>
  <h2>Now</h2>
  <div class="meter" id="row_blow"><span>Blow</span><div class="bar"><i id="bar_blow"></i></div><b id="num_blow">0</b></div>
  <div class="meter" id="row_suck"><span>Suck</span><div class="bar"><i id="bar_suck"></i></div><b id="num_suck">0</b></div>
  <div class="meter" id="row_tiltA"><span>Tilt A</span><div class="bar"><i id="bar_tiltA"></i></div><b id="num_tiltA">0</b></div>
  <div class="meter" id="row_tiltB"><span>Tilt B</span><div class="bar"><i id="bar_tiltB"></i></div><b id="num_tiltB">0</b></div>
  <div class="meter apart" id="row_battery" hidden><span>Battery</span><div class="bar"><i id="bar_battery"></i></div><b id="num_battery">-</b></div>
  <p class="note">Pressure <b id="pressure">-</b>, rest from <b id="rest_low">-</b> to <b id="rest_high">-</b>.
    Tilt in use: <b id="tilt_now">-</b>. <span id="note_now"></span> <span id="rate"></span> <span id="battery"></span></p>
  <p><button type="button" id="pause" data-do="sending">Pause</button></p>
</section>

<section>
  <h2>Playing mode</h2>
  <p class="note">What breath and tilt do. Choose one, then press Save.</p>
  <div class="modes">
    <button type="button" data-choose="0">Classic</button>
    <button type="button" data-choose="1">MPE notes</button>
    <button type="button" data-choose="2">MIDI notes</button>
    <button type="button" data-choose="3">Arpeggio</button>
  </div>
  <!-- the setting itself: the buttons above choose in this list, which is not shown -->
  <select id="play_mode" name="play_mode" hidden>
    <option value="0">Classic</option>
    <option value="1">MPE notes</option>
    <option value="2">MIDI notes</option>
    <option value="3">Arpeggio</option>
  </select>
  <p class="note" id="about_mode"></p>
  <div data-mode="3">
    <div class="field">
      <label for="arp_bpm">Tempo, in beats a minute<small>20 to 300. This is Respire's own clock: nothing keeps it in step with another program, so type the same tempo there.</small></label>
      <input id="arp_bpm" name="arp_bpm" type="number" step="any" min="20" max="300">
    </div>
    <div class="field">
      <label for="arp_rate">Notes to the beat</label>
      <select id="arp_rate" name="arp_rate">
        <option value="1">1: quarter notes</option>
        <option value="2">2: eighth notes</option>
        <option value="3">3: triplets</option>
        <option value="4">4: sixteenth notes</option>
      </select>
    </div>
    <div class="field">
      <label for="arp_pattern">Order of the notes</label>
      <select id="arp_pattern" name="arp_pattern">
        <option value="0">Up</option>
        <option value="1">Down</option>
        <option value="2">Up and down</option>
        <option value="3">Any</option>
      </select>
    </div>
    <div class="field">
      <label for="arp_notes">Notes in the chord<small>1 to 8. With 1 the same note repeats.</small></label>
      <input id="arp_notes" name="arp_notes" type="number" min="1" max="8">
    </div>
    <div class="field">
      <label for="arp_step">Notes of the scale between them<small>2 takes every other note of the scale: with major or minor that is a chord, and which chord follows the scale as tilt A moves. 1 gives a run of neighbouring notes.</small></label>
      <input id="arp_step" name="arp_step" type="number" min="1" max="7">
    </div>
    <div class="field">
      <label for="arp_gate">Length of each note, in percent<small>Of the time to the next note. 100: each note lasts until the next one starts.</small></label>
      <input id="arp_gate" name="arp_gate" type="number" min="5" max="100">
    </div>
  </div>
  <div data-mode="1 2 3">
    <p class="note" data-mode="1">Set what receives the notes to MPE. Both tilts are used, whatever the tilt mode: set the positions of tilt A to choose notes and bend them, and those of tilt B for slide. The breath, tilt and smoothing settings below apply as usual.</p>
    <p class="note" data-mode="2">The notes are on the MIDI channel of the controllers. Set the positions of tilt A to choose notes: it is used for that whatever the tilt mode. Everything below applies as in the classic mode.</p>
    <p class="note" data-mode="3">The chord is built on the note that tilt A chooses, from these notes. They are on the MIDI channel of the controllers, and everything below applies as in the classic mode.</p>
    <div class="field">
      <label for="note_low">Lowest note<small>The note at the lowest position of tilt A, as a MIDI note number: 48 is C3, 60 is C4 (middle C), 72 is C5. The scale starts on this note.</small></label>
      <input id="note_low" name="note_low" type="number" min="0" max="127">
    </div>
    <div class="field">
      <label for="note_high">Highest note<small>The note at the highest position of tilt A. Fewer notes between the two are easier to hit.</small></label>
      <input id="note_high" name="note_high" type="number" min="0" max="127">
    </div>
    <div class="field">
      <label for="note_scale">Scale<small>A note starts on the note of this scale nearest to where tilt A is.</small></label>
      <select id="note_scale" name="note_scale">
        <option value="0">Every semitone</option>
        <option value="1">Major</option>
        <option value="2">Minor</option>
        <option value="3">Major, five notes</option>
        <option value="4">Minor, five notes</option>
      </select>
    </div>
    <div class="field">
      <label for="note_end">A note ends<small>With a suck: the note, or the arpeggio, goes on when blowing stops, until you suck.</small></label>
      <select id="note_end" name="note_end">
        <option value="0">When blowing stops</option>
        <option value="1">With a suck</option>
      </select>
    </div>
    <div class="field">
      <label for="note_hold">A full blow holds the note<small>Blow until the Blow bar is full and stay there for 2 seconds: the note, or the arpeggio, then goes on by itself, whatever you blow or tilt after that. To take it back, let go, then give it a full blow for 2 seconds again. Pausing ends it too.</small></label>
      <input id="note_hold" name="note_hold" type="checkbox">
    </div>
    <div class="field">
      <label for="note_vel_blow">Velocity follows the blow<small>A blow that starts hard gives a note a high velocity, a gentle one a low velocity. The line under the bars above shows the velocity of the last note. Velocity is only how a note starts: see "Blow also as aftertouch" for what follows the blow after that.</small></label>
      <input id="note_vel_blow" name="note_vel_blow" type="checkbox">
    </div>
    <div class="field" id="field_attack">
      <label for="note_attack_ms">Blow measured for, in milliseconds<small>The start of a blow is watched this long, and the note starts after it. Longer: soft and hard starts are told apart better, but every note comes that much later.</small></label>
      <input id="note_attack_ms" name="note_attack_ms" type="number" min="0" max="100">
    </div>
    <div class="field" id="field_velocity">
      <label for="note_velocity">Fixed velocity<small>Every note has this velocity.</small></label>
      <input id="note_velocity" name="note_velocity" type="number" min="1" max="127">
    </div>
    <div class="field" data-mode="2 3">
      <label for="note_aftertouch">Blow also as aftertouch<small>While a note sounds, how hard you blow is sent as channel aftertouch too, beside the blow controller. For instruments that follow aftertouch. To change how loud a note is while it sounds on almost any instrument, set the CC number of blow to 11 (expression) in the MIDI part below.</small></label>
      <input id="note_aftertouch" name="note_aftertouch" type="checkbox">
    </div>
    <div class="field" data-mode="1">
      <label for="mpe_bend_range">Pitch bend range, in semitones<small>Moving tilt A while a note sounds slides its pitch. For the slide to land on the right notes, this has to be the pitch bend range of the instrument that plays them: 48 unless it was changed there. 0: tilt A does not bend the pitch.</small></label>
      <input id="mpe_bend_range" name="mpe_bend_range" type="number" min="0" max="96">
    </div>
    <div class="field" data-mode="1">
      <label for="mpe_channel">Channel of the notes<small>2 is the first note channel of an MPE instrument whose main channel is 1.</small></label>
      <input id="mpe_channel" name="mpe_channel" type="number" min="1" max="16">
    </div>
  </div>
</section>

<section>
  <h2>Breath</h2>
  <p class="note">These numbers are in the sensor's own pressure scale, the one shown as "Pressure" above.</p>
  <div class="field">
    <label>Rest pressure<small>Measured at power-up. If blow or suck does not go back to 0, leave the tube alone and measure it again.</small></label>
    <button type="button" data-do="rest">Measure now</button>
  </div>
  <div class="field">
    <label for="rest_margin">Dead band around rest<small>Wider: small pressure changes around rest are ignored.</small></label>
    <input id="rest_margin" name="rest_margin" type="number" step="any" min="0.02" max="2">
  </div>
  <div class="field">
    <label for="blow_full">Blow: pressure for the highest value (127)<small>Lower: the top is reached without blowing as hard. 65.53 is the sensor's limit.</small></label>
    <input id="blow_full" name="blow_full" type="number" step="any" min="1" max="65.53">
    <button type="button" class="use" data-use="peakBlow" data-into="blow_full">Use the strongest blow so far: <b id="peak_blow">-</b></button>
  </div>
  <div class="field">
    <label for="suck_full">Suck: pressure for the highest value (127)<small>Closer to 0: the top is reached without sucking as hard. -57.1 is the sensor's limit.</small></label>
    <input id="suck_full" name="suck_full" type="number" step="any" min="-57.1" max="-1">
    <button type="button" class="use" data-use="peakSuck" data-into="suck_full">Use the strongest suck so far: <b id="peak_suck">-</b></button>
  </div>
  <div class="field">
    <label for="curve_blow">Blow: response curve<small>To the right, high values are reached sooner. To the left, the start is softer. In the middle it is a straight line.</small></label>
    <div class="shape"><svg viewBox="0 0 100 60"><path/><text></text></svg><input id="curve_blow" name="curve_blow" type="range" min="-1" max="1" step="0.05"></div>
  </div>
  <div class="field">
    <label for="curve_suck">Suck: response curve<small>As for blow.</small></label>
    <div class="shape"><svg viewBox="0 0 100 60"><path/><text></text></svg><input id="curve_suck" name="curve_suck" type="range" min="-1" max="1" step="0.05"></div>
  </div>
  <div class="buttons"><button type="button" data-do="peaks">Forget the strongest blow and suck</button></div>
</section>

<section>
  <h2>Tilt</h2>
  <div class="field" data-mode="0 2 3">
    <label for="tilt_mode">Tilt after power-up<small>Saving a change also switches to it now. A double tap still steps through the modes.</small></label>
    <select id="tilt_mode" name="tilt_mode">
      <option value="0">Off</option>
      <option value="1">A</option>
      <option value="2">B</option>
      <option value="3">A and B</option>
    </select>
  </div>
  <p class="note">A tilt is a movement between two positions that you choose: for example tipping the device forward and back for A, and leaning it left and right for B. Hold the device at one end of the movement, keep it still and press the button for that end. It is kept at once, there is nothing to save. The value then follows the angle, from 0 at the lowest position to 127 at the highest, and the bars above show it.</p>
  <div class="field">
    <label>A: lowest position<small id="position_0">-</small></label>
    <button type="button" data-do="tilt" data-with="position=0">Use where it is now</button>
  </div>
  <div class="field">
    <label>A: highest position<small id="position_1">-</small></label>
    <button type="button" data-do="tilt" data-with="position=1">Use where it is now</button>
  </div>
  <p class="note" id="about_tiltA"></p>
  <div class="field">
    <label for="curve_tilt_a">A: response curve<small>To the right, high values are reached sooner. To the left, the start is softer.</small></label>
    <div class="shape"><svg viewBox="0 0 100 60"><path/><text></text></svg><input id="curve_tilt_a" name="curve_tilt_a" type="range" min="-1" max="1" step="0.05"></div>
  </div>
  <div class="field">
    <label for="tilt_a_split">A: split in two<small>Two controllers instead of one, like blow and suck. Both are 0 at the rest position. One rises to 127 towards the highest position, the other towards the lowest.</small></label>
    <input id="tilt_a_split" name="tilt_a_split" type="checkbox">
  </div>
  <div class="field">
    <label>A: rest position<small id="position_4">-</small></label>
    <button type="button" data-do="tilt" data-with="position=4">Use where it is now</button>
  </div>
  <div class="field">
    <label>B: lowest position<small id="position_2">-</small></label>
    <button type="button" data-do="tilt" data-with="position=2">Use where it is now</button>
  </div>
  <div class="field">
    <label>B: highest position<small id="position_3">-</small></label>
    <button type="button" data-do="tilt" data-with="position=3">Use where it is now</button>
  </div>
  <p class="note" id="about_tiltB"></p>
  <div class="field">
    <label for="curve_tilt_b">B: response curve<small>As for A.</small></label>
    <div class="shape"><svg viewBox="0 0 100 60"><path/><text></text></svg><input id="curve_tilt_b" name="curve_tilt_b" type="range" min="-1" max="1" step="0.05"></div>
  </div>
  <div class="field">
    <label for="tilt_b_split">B: split in two<small>As for A.</small></label>
    <input id="tilt_b_split" name="tilt_b_split" type="checkbox">
  </div>
  <div class="field">
    <label>B: rest position<small id="position_5">-</small></label>
    <button type="button" data-do="tilt" data-with="position=5">Use where it is now</button>
  </div>
  <div class="field">
    <label for="tilt_rest_band">Dead band around the rest position, in degrees<small>For a split tilt: this close to rest, on either side, both of its controllers stay at 0.</small></label>
    <input id="tilt_rest_band" name="tilt_rest_band" type="number" step="any" min="0" max="30">
  </div>
</section>

<section>
  <h2>Smoothing</h2>
  <div class="field">
    <label for="filtering">Smooth the breath and tilt values<small>Strong while a value is held, almost none while it moves fast.</small></label>
    <input id="filtering" name="filtering" type="checkbox">
  </div>
  <div class="field">
    <label for="filter_cutoff">Smoothing while a value is held, in Hz<small>Lower is steadier, but slow small changes follow later.</small></label>
    <input id="filter_cutoff" name="filter_cutoff" type="number" step="any" min="0.05" max="50">
  </div>
  <div class="field">
    <label for="filter_beta">Letting go when the value moves<small>Higher responds faster, but is less steady while moving.</small></label>
    <input id="filter_beta" name="filter_beta" type="number" step="any" min="0" max="2">
  </div>
  <div class="field">
    <label for="hysteresis">Step hysteresis<small>How far a value has to move past the next MIDI step before it is sent, so it does not flicker between two steps. 0 is off. With fine steps (under MIDI) a small fixed one is used.</small></label>
    <input id="hysteresis" name="hysteresis" type="number" step="any" min="0" max="1">
  </div>
</section>

<section data-mode="0 2 3">
  <h2>MIDI</h2>
  <div class="field">
    <label for="midi_channel">Channel<small>1 to 16, for all controllers. The notes of the MIDI notes and arpeggio modes are on it too.</small></label>
    <input id="midi_channel" name="midi_channel" type="number" min="1" max="16">
  </div>
  <div class="field">
    <label for="cc_blow">Blow: CC number<small>2 is breath controller.</small></label>
    <input id="cc_blow" name="cc_blow" type="number" min="0" max="127">
  </div>
  <div class="field">
    <label for="cc_suck">Suck: CC number<small>1 is mod wheel.</small></label>
    <input id="cc_suck" name="cc_suck" type="number" min="0" max="127">
  </div>
  <div class="field">
    <label for="cc_tilt_a">Tilt A: CC number<small>When A is split: for its side towards the highest position.</small></label>
    <input id="cc_tilt_a" name="cc_tilt_a" type="number" min="0" max="127">
  </div>
  <div class="field">
    <label for="cc_tilt_a_low">Tilt A, low side: CC number<small>Only when A is split: for its side towards the lowest position.</small></label>
    <input id="cc_tilt_a_low" name="cc_tilt_a_low" type="number" min="0" max="127">
  </div>
  <div class="field">
    <label for="cc_tilt_b">Tilt B: CC number</label>
    <input id="cc_tilt_b" name="cc_tilt_b" type="number" min="0" max="127">
  </div>
  <div class="field">
    <label for="cc_tilt_b_low">Tilt B, low side: CC number</label>
    <input id="cc_tilt_b_low" name="cc_tilt_b_low" type="number" min="0" max="127">
  </div>
  <div class="field">
    <label for="fine_steps">Fine steps<small>16384 steps instead of 128, as 14 bit controllers: the fine part of each value is sent on its CC number + 32, so leave those numbers free. Only for CC numbers 0 to 31, and only if what receives them knows 14 bit controllers. To let a program learn a controller, use the buttons below.</small></label>
    <input id="fine_steps" name="fine_steps" type="checkbox">
  </div>
  <div class="field">
    <label>MIDI learn: send one controller alone<small>When a program is waiting to learn a controller, press that controller here. The device sends it by itself, from 0 to 127 and back, with nobody blowing or tilting, on the CC number that was last saved. Everything else is then paused, so that nothing gets in the way: press Resume when the program has learned what it should. If tilt is on, press Pause before the program starts to listen.</small></label>
    <div class="row">
      <button type="button" data-do="learn" data-with="control=0">Blow</button>
      <button type="button" data-do="learn" data-with="control=1">Suck</button>
      <button type="button" data-do="learn" data-with="control=2">Tilt A</button>
      <button type="button" data-do="learn" data-with="control=4">Tilt A, low side</button>
      <button type="button" data-do="learn" data-with="control=3">Tilt B</button>
      <button type="button" data-do="learn" data-with="control=5">Tilt B, low side</button>
      <button type="button" data-do="sending">Pause</button>
    </div>
  </div>
</section>

<section>
  <h2>Device</h2>
  <div class="field">
    <label for="viz_stream">Answer the visualizer app<small>Nothing is sent to it while the app is closed.</small></label>
    <input id="viz_stream" name="viz_stream" type="checkbox">
  </div>
  <div class="field">
    <label for="battery_pin">Battery: measured on GPIO<small>Only on a board that brings its battery to one of these pins, halved by two resistors. Most that do use 35. <a href="/hardware">What is on each pin</a></small><small id="about_battery">-</small></label>
    <select id="battery_pin" name="battery_pin">
      <option value="0">None</option>
      <option value="32">32</option>
      <option value="33">33</option>
      <option value="34">34</option>
      <option value="35">35</option>
      <option value="36">36</option>
      <option value="37">37</option>
      <option value="38">38</option>
      <option value="39">39</option>
    </select>
  </div>
  <div class="field">
    <label for="battery_ratio">Battery: volts at the battery for 1 volt at the pin<small>2 with two equal resistors. If a voltmeter on the battery shows another voltage than this page, change this number in proportion.</small></label>
    <input id="battery_ratio" name="battery_ratio" type="number" step="any" min="1" max="10">
  </div>
  <div class="buttons">
    <button type="button" data-do="wifi">Choose another WiFi network</button>
    <button type="button" data-do="restart">Restart</button>
    <button type="button" data-do="defaults">Back to the default settings</button>
  </div>
</section>

</main>

<div id="savebar"><div>
  <span id="message" class="note"></span>
  <button type="button" id="save">Save</button>
</div></div>

<script>
const $ = id => document.getElementById(id);
const fields = [...document.querySelectorAll('input[name], select[name]')];
const tiltModes = ['off', 'A', 'B', 'A and B'];
const questions = {
  wifi: 'Restart into the WiFi setup page? The device stops playing until it is back on a network.',
  restart: 'Restart the device?',
  defaults: 'Put every setting on this page back to its default? The tilt positions are forgotten too.'
};
// shown while the device is at work on one of the buttons
const waits = { rest: 'Measuring...', tilt: 'Hold it still...', learn: 'Sending...' };
let state = null;                   // the latest answer to /state
let busy = false;                   // a button's request is on its way: the live values wait for it

function say(text, bad) {
  $('message').textContent = text;
  $('message').className = bad ? 'bad' : 'note';
}

// Ask the device. With a body it is a change (POST), without one it only reads.
async function call(path, body, wait) {
  const stop = new AbortController();
  const timer = setTimeout(() => stop.abort(), wait || 8000);
  try {
    const options = { signal: stop.signal };
    if (body !== undefined) {
      options.method = 'POST';
      options.headers = { 'Content-Type': 'application/x-www-form-urlencoded', 'X-Respire': '1' };
      options.body = body;
    }
    const answer = await fetch(path, options);
    if (!answer.ok) throw new Error(answer.status);
    return await answer.json();
  } finally {
    clearTimeout(timer);
  }
}

// The response curve, as the device works it out (applyCurve in respire_util.h)
function curved(x, curve) {
  const k = 5 * curve;
  return Math.abs(k) < 0.01 ? x : (1 - Math.exp(-k * x)) / (1 - Math.exp(-k));
}

// Draw the curve that a slider stands at, in the little picture above it: in goes from left to
// right, out from bottom to top. Its number goes in the corner the line stays away from.
function drawCurve(slider) {
  const curve = +slider.value;
  let line = '';
  for (let i = 0; i <= 25; i++) {
    line += (i ? 'L' : 'M') + (4 + 92 * i / 25).toFixed(1) + ' ' + (56 - 52 * curved(i / 25, curve)).toFixed(1);
  }
  slider.parentNode.querySelector('path').setAttribute('d', line);
  const number = slider.parentNode.querySelector('text');
  number.textContent = curve.toFixed(2).replace('-', '\u2212');
  number.setAttribute('x', curve < 0 ? 6 : 94);
  number.setAttribute('y', curve < 0 ? 14 : 54);
  number.setAttribute('text-anchor', curve < 0 ? 'start' : 'end');
}

async function loadSettings() {
  const settings = await call('/settings');
  for (const field of fields) {
    if (!(field.name in settings)) continue;
    if (field.type === 'checkbox') field.checked = !!settings[field.name];
    else field.value = settings[field.name];
    field.classList.remove('bad');
    if (field.type === 'range') drawCurve(field);
  }
  showMode();
}

async function save() {
  const body = new URLSearchParams();
  for (const field of fields) {
    body.set(field.name, field.type === 'checkbox' ? (field.checked ? '1' : '0') : field.value.trim());
  }
  say('Saving...');
  try {
    const answer = await call('/save', body.toString());
    for (const field of fields) field.classList.toggle('bad', answer.refused.includes(field.name));
    if (answer.refused.length) {
      say('Saved, except the fields marked in red: empty or out of range.', true);
    } else {
      await loadSettings();
      say('Saved.');
    }
  } catch (error) {
    say('Not saved: the device did not answer.', true);
  }
}

// One bar. A split tilt goes from -127 to 127: its bar starts in the middle, and goes left for
// the low side.
function meter(name, value, sent, split) {
  const bar = $('bar_' + name);
  const width = Math.min(100, Math.abs(value) / 1.27) / (split ? 2 : 1);
  bar.style.width = width + '%';
  bar.style.marginLeft = split ? (value < 0 ? 50 - width : 50) + '%' : 0;
  bar.parentNode.classList.toggle('split', !!split);
  $('num_' + name).textContent = String(Math.round(value)).replace('-', '\u2212');
  $('row_' + name).classList.toggle('off', !sent);
}

// What there is to say about one tilt: name is 'A' or 'B', set says which of its two positions
// are set (bit 0 the lowest, bit 1 the highest), arc is the angle between them in degrees, and
// rest how far its rest position is from the lowest one.
function aboutTilt(name, set, usable, arc, split, rest) {
  const note = $('about_tilt' + name);
  let text = 'Tilt ' + name + ' runs over ' + arc + ' degrees.';
  if (split) text += ' Its rest position is ' + rest + ' degrees from the lowest position.';
  if (set !== 3) {
    text = 'Tilt ' + name + ' stays at 0 until both positions are set.';
  } else if (!usable && arc < 90) {
    text = 'The two positions of tilt ' + name + ' are too close together (' + arc +
           ' degrees), so it stays at 0. Set one of them again, further away.';
  } else if (!usable) {
    text = 'The two positions of tilt ' + name + ' are almost opposite (' + arc +
           ' degrees), so it stays at 0. A tilt has to be less than half a turn: set one of them again.';
  }
  note.textContent = text;
  note.className = (set === 3 && !usable) ? 'note bad' : 'note';
}

// What each playing mode does, for the text under the list of modes
const aboutModes = [
  'Blow, suck and the two tilts are each sent as a MIDI controller. This is how Respire always worked.',
  'For instruments that know MPE. Blowing plays a note. Tilt A chooses the note and then bends it, how hard you blow is its pressure, and tilt B its slide (CC 74). The controllers are not sent.',
  'For any instrument. Blowing plays a note, chosen with tilt A: move it to another note while blowing and that note plays. While it sounds, the blow goes on shaping it: as the blow controller (CC 2, breath) and as aftertouch. The other controllers are sent as in the classic mode.',
  'For any instrument. While you blow, the notes of a chord are played one after the other, in time. Tilt A chooses the note the chord is built on, and how hard you blow is the velocity of each note. The controllers are sent as in the classic mode.',
];
const noteNames = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

// The playing mode is chosen with a row of buttons. The settings that belong to some modes are
// only shown while one of those modes is chosen (data-mode says which, as "1 2"). They are
// saved all the same.
let modeInUse = -1;               // the mode the device is in, once it has said so
function showMode() {
  const mode = $('play_mode').value;
  let about = aboutModes[mode] || '';
  if (modeInUse >= 0 && String(modeInUse) !== mode) about += ' Not in use yet: press Save to switch to it.';
  $('about_mode').textContent = about;
  for (const button of document.querySelectorAll('[data-choose]')) {
    button.classList.toggle('on', button.dataset.choose === mode);
    button.setAttribute('aria-pressed', button.dataset.choose === mode);
  }
  for (const part of document.querySelectorAll('[data-mode]')) {
    part.hidden = !part.dataset.mode.split(' ').includes(mode);
  }
  showVelocity();
}

// Of the two ways a note gets its velocity, only the settings of the one in use are shown
function showVelocity() {
  const follows = $('note_vel_blow').checked;
  $('field_attack').hidden = !follows;
  $('field_velocity').hidden = follows;
}

function show(s) {
  let text = 'Playing.';
  if (!s.bridge) text = 'Looking for TouchOSC Bridge. No MIDI is sent until it is found.';
  else if (!s.sending) text = 'Paused: nothing is sent. A single tap does that too.';
  if (!s.pressureOn) text += ' The pressure sensor did not answer at start-up: breath is off until a restart.';
  if (!s.accelOn) text += ' The accelerometer did not answer at start-up: tilt and taps are off until a restart.';
  if (s.batteryLow) text += ' The battery is low: charge it soon.';
  $('status').textContent = text;
  $('status').className = s.batteryLow ? 'note bad' : 'note';
  for (const button of document.querySelectorAll('[data-do=sending]')) {
    button.textContent = s.sending ? 'Pause' : 'Resume';
  }

  meter('blow', s.blow, s.pressureOn);
  meter('suck', s.suck, s.pressureOn);
  meter('tiltA', s.tiltA, s.accelOn && s.usableA && (s.tiltsUsed & 1), s.splitA);
  meter('tiltB', s.tiltB, s.accelOn && s.usableB && (s.tiltsUsed & 2), s.splitB);
  $('pressure').textContent = s.pressure.toFixed(2);
  $('rest_low').textContent = s.restLow.toFixed(2);
  $('rest_high').textContent = s.restHigh.toFixed(2);
  $('tilt_now').textContent = tiltModes[s.tiltsUsed] || '-';
  // a mode that plays notes: the one sounding now, as "Note C4 (60), velocity 90."
  if (s.mode !== modeInUse) {
    modeInUse = s.mode;
    showMode();
  }
  let note = '';
  if (s.mode !== 0) {
    note = s.note < 0 ? 'No note' : 'Note ' + noteNames[s.note % 12] + (Math.floor(s.note / 12) - 1) + ' (' + s.note + ')';
    // the velocity stays up after the note, so that it can be read at leisure
    note += s.velocity > 0 ? (s.note < 0 ? ', the last one had velocity ' : ', velocity ') + s.velocity + '.' : '.';
    if (s.held) note += ' Held: a full blow for 2 seconds lets it go.';
  }
  $('note_now').textContent = note;
  $('rate').textContent = s.rate > 0 ? s.rate + ' breath readings per second.' : '';
  $('peak_blow').textContent = s.peakBlow > s.restHigh ? s.peakBlow.toFixed(2) : '-';
  $('peak_suck').textContent = s.peakSuck < s.restLow ? s.peakSuck.toFixed(2) : '-';
  // positions 0 to 3 are the two ends of A and of B, 4 and 5 their rest positions
  for (let number = 0; number < 6; number++) {
    const unset = number < 4 ? 'Not set yet.' : 'Only for a split tilt. Not set: half way between its two positions.';
    $('position_' + number).textContent = (s.positionsSet >> number) & 1 ? 'Set.' : unset;
  }
  aboutTilt('A', s.positionsSet & 3, s.usableA, s.arcA, s.splitA, s.restA);
  aboutTilt('B', (s.positionsSet >> 2) & 3, s.usableB, s.arcB, s.splitB, s.restB);

  // battery: a bar of its own, only when the device finds one. How full is a rough guide, so
  // it is shown to the nearest 5 %
  const battery = s.battery.toFixed(2) + '\u00a0V';     // (a space that keeps the two on one line)
  const percent = Math.round(s.batteryPercent / 5) * 5;
  $('row_battery').hidden = !s.batteryOk;
  $('row_battery').classList.toggle('low', !!s.batteryLow);
  $('bar_battery').style.width = percent + '%';
  $('num_battery').textContent = percent + '%';
  $('battery').textContent = s.batteryOk ? 'Battery ' + battery + '.' : '';
  $('battery').className = s.batteryLow ? 'bad' : '';
  let about = 'Not measured.';
  if (s.batteryOk) about = 'Now ' + battery + ', about ' + percent + '% full. On the charger it reads fuller than it is.';
  else if (s.battery > 0) about = 'Now ' + battery + ': that is not a battery, so none is shown.';
  $('about_battery').textContent = about;
}

// The value a "Use the strongest ..." button would put in its field, or null if there is none yet
function useValue(what) {
  if (!state) return null;
  if (what === 'peakBlow') return state.peakBlow > state.restHigh ? state.peakBlow : null;
  return state.peakSuck < state.restLow ? state.peakSuck : null;
}

// Ask for the live values again and again, but only while the page is looked at
async function poll() {
  if (!document.hidden && !busy) {
    try {
      state = await call('/state', undefined, 3000);
      show(state);
    } catch (error) {
      $('status').textContent = 'The device does not answer.';
      $('status').className = 'bad';
    }
  }
  setTimeout(poll, document.hidden ? 1000 : 250);
}

for (const field of fields) {
  field.addEventListener('input', () => {
    if (field.type === 'range') drawCurve(field);
    if (field.id === 'play_mode') showMode();
    if (field.id === 'note_vel_blow') showVelocity();
    say('Changed, not saved yet.');
  });
}

for (const button of document.querySelectorAll('[data-choose]')) {
  button.addEventListener('click', () => {
    $('play_mode').value = button.dataset.choose;
    $('play_mode').dispatchEvent(new Event('input'));
  });
}

for (const button of document.querySelectorAll('[data-use]')) {
  button.addEventListener('click', () => {
    const value = useValue(button.dataset.use);
    if (value === null) {
      say('Nothing to use yet: blow or suck first.', true);
      return;
    }
    $(button.dataset.into).value = +value.toFixed(2);
    say('Changed, not saved yet.');
  });
}

for (const button of document.querySelectorAll('[data-do]')) {
  button.addEventListener('click', async () => {
    const what = button.dataset.do;
    if (questions[what] && !confirm(questions[what])) return;
    button.disabled = true;
    busy = true;
    if (waits[what]) say(waits[what]);
    try {
      // some buttons say more than what to do: data-with="position=0"
      const more = button.dataset.with ? '&' + button.dataset.with : '';
      const answer = await call('/do', 'what=' + what + more, 10000);
      say(answer.message, !answer.ok);
      if (what === 'defaults') await loadSettings();
    } catch (error) {
      say('The device did not answer.', true);
    }
    busy = false;
    button.disabled = false;
  });
}

$('save').addEventListener('click', save);
showMode();
loadSettings().catch(() => say('The settings could not be read. Reload the page.', true));
poll();
</script>
</body>
</html>
)RESPIRE";
