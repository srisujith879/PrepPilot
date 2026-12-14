// Ctrl/Cmd+K: jump to any screen or question without the mouse.
import { useEffect, useRef, useState } from 'react';

export interface Command { label: string; hint?: string; run: () => void }

export default function CommandPalette({ commands, onClose }: { commands: Command[]; onClose: () => void }) {
  const [query, setQuery] = useState('');
  const [selected, setSelected] = useState(0);
  const input = useRef<HTMLInputElement>(null);
  const matches = commands.filter((c) => `${c.label} ${c.hint ?? ''}`.toLowerCase().includes(query.toLowerCase())).slice(0, 9);

  useEffect(() => {
    const previous = document.activeElement as HTMLElement | null;
    input.current?.focus();
    return () => previous?.focus(); // return focus where the person was
  }, []);

  const choose = (command?: Command) => {
    if (!command) return;
    onClose();
    command.run();
  };

  return (
    <div className="overlay" onMouseDown={onClose}>
      <div className="palette" role="dialog" aria-modal="true" aria-label="Command palette" onMouseDown={(e) => e.stopPropagation()}>
        <input ref={input} value={query} placeholder="Search screens and questions" role="combobox" aria-expanded="true"
          aria-controls="palette-list" aria-activedescendant={matches[selected] ? `command-${selected}` : undefined}
          onChange={(e) => { setQuery(e.target.value); setSelected(0); }}
          onKeyDown={(e) => {
            if (e.key === 'Escape') onClose();
            if (e.key === 'Tab') e.preventDefault(); // keep focus inside the dialog
            if (e.key === 'Enter') choose(matches[selected]);
            if (e.key === 'ArrowDown') { e.preventDefault(); setSelected((s) => Math.min(s + 1, matches.length - 1)); }
            if (e.key === 'ArrowUp') { e.preventDefault(); setSelected((s) => Math.max(s - 1, 0)); }
          }} />
        <ul id="palette-list" role="listbox">
          {matches.map((c, i) => (
            <li key={c.label} id={`command-${i}`} role="option" aria-selected={i === selected}
              onMouseEnter={() => setSelected(i)} onClick={() => choose(c)}>
              <span>{c.label}</span>
              {c.hint && <span className="muted">{c.hint}</span>}
            </li>
          ))}
          {matches.length === 0 && <li className="muted">Nothing matches “{query}”.</li>}
        </ul>
      </div>
    </div>
  );
}
