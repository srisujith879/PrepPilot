// The signature interaction: a radar of eight skills you can replay over the last two weeks.
import { motion, useReducedMotion } from 'motion/react';
import { useEffect, useState } from 'react';
import type { Dashboard } from '../lib/api';
import { point, radarPath } from '../lib/radar';

const SIZE = 460;
const CENTRE = SIZE / 2;
const RADIUS = 150;

export default function SkillRadar({ radar }: { radar: Dashboard['radar'] }) {
  const last = radar.history.length - 1;
  const [frame, setFrame] = useState(last);
  const [playing, setPlaying] = useState(false);
  const [focus, setFocus] = useState<number | null>(null);
  const reduced = useReducedMotion();

  useEffect(() => {
    if (!playing) return;
    const timer = window.setInterval(() => {
      setFrame((f) => {
        if (f >= last) { setPlaying(false); return last; }
        return f + 1;
      });
    }, 420);
    return () => window.clearInterval(timer);
  }, [playing, last]);

  const shown = radar.history[frame];
  const before = radar.history[0].values;
  const when = shown.daysAgo === 0 ? 'Today' : shown.daysAgo === 1 ? 'Yesterday' : `${shown.daysAgo} days ago`;
  const change = focus === null ? 0 : shown.values[focus] - before[focus];
  const transition = reduced ? { duration: 0 } : { type: 'spring' as const, stiffness: 140, damping: 18 };

  return (
    <div className="radar">
      <svg viewBox={`-100 15 ${SIZE + 200} ${SIZE - 15}`} role="group" aria-label="Skill radar">
        {[25, 50, 75, 100].map((level) => (
          <path key={level} className="ring" d={radarPath(radar.skills.map(() => level), RADIUS, CENTRE)} />
        ))}
        {radar.skills.map((skill, i) => {
          const [x, y] = point(i, radar.skills.length, RADIUS, CENTRE);
          return <line key={skill} className="spoke" x1={CENTRE} y1={CENTRE} x2={x} y2={y} />;
        })}
        <path className="ghost" d={radarPath(before, RADIUS, CENTRE)} />
        <motion.path className="shape" initial={{ d: radarPath(radar.skills.map(() => 0), RADIUS, CENTRE) }}
          animate={{ d: radarPath(shown.values, RADIUS, CENTRE) }} transition={transition} />
        {radar.skills.map((skill, i) => {
          const [x, y] = point(i, radar.skills.length, RADIUS + 26, CENTRE);
          const anchor = Math.abs(x - CENTRE) < 10 ? 'middle' : x > CENTRE ? 'start' : 'end';
          const [first, ...others] = skill.split(' '); // two short lines fit on phones
          const rest = others.join(' ');
          const [dx, dy] = point(i, radar.skills.length, (shown.values[i] / 100) * RADIUS, CENTRE);
          return (
            <g key={skill} className={`axis ${focus === i ? 'active' : ''}`} tabIndex={0}
              aria-label={`${skill}: ${shown.values[i]} out of 100`}
              onMouseEnter={() => setFocus(i)} onFocus={() => setFocus(i)}
              onMouseLeave={() => setFocus(null)} onBlur={() => setFocus(null)}>
              <motion.circle r={focus === i ? 7 : 4} initial={{ cx: CENTRE, cy: CENTRE }} animate={{ cx: dx, cy: dy }} transition={transition} />
              <text x={x} y={y - 8} textAnchor={anchor} dominantBaseline="middle">
                <tspan x={x}>{first}</tspan>
                {rest && <tspan x={x} dy="1.15em">{rest}</tspan>}
              </text>
            </g>
          );
        })}
      </svg>
      <p className="readout" aria-live="polite">
        {focus === null
          ? 'Point at a skill to see how it changed. The dashed outline is where you started.'
          : `${radar.skills[focus]}: ${shown.values[focus]}/100, ${change === 0 ? 'no change' : `${change > 0 ? 'up' : 'down'} ${Math.abs(change)}`} since two weeks ago.`}
      </p>
      <div className="scrubber">
        <button className="button" onClick={() => { if (!playing && frame >= last) setFrame(0); setPlaying(!playing); }}>
          {playing ? 'Pause' : 'Replay two weeks'}
        </button>
        <input type="range" min={0} max={last} value={frame} aria-label="Day shown on the radar" aria-valuetext={when}
          onChange={(e) => { setPlaying(false); setFrame(Number(e.target.value)); }} />
        <output>{when}</output>
      </div>
    </div>
  );
}
