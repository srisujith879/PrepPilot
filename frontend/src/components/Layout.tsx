// App frame: navigation, keyboard shortcuts and the command palette.
import { useEffect, useRef, useState } from 'react';
import { NavLink, Outlet, useNavigate } from 'react-router';
import { api, type Question } from '../lib/api';
import { useAuth } from '../lib/auth';
import { toggleTheme } from '../lib/theme';
import CommandPalette, { type Command } from './CommandPalette';

const SCREENS = [
  { to: '/', label: 'Dashboard', key: 'd' },
  { to: '/questions', label: 'Questions', key: 'q' },
  { to: '/rooms', label: 'Mock interviews', key: 'r' },
];

export default function Layout() {
  const { user, signOut } = useAuth();
  const navigate = useNavigate();
  const [palette, setPalette] = useState(false);
  const [questions, setQuestions] = useState<Question[]>([]);
  const pendingG = useRef(0);

  useEffect(() => {
    if (palette && questions.length === 0)
      api<{ questions: Question[] }>('/questions').then((r) => setQuestions(r.questions), () => {});
  }, [palette, questions.length]);

  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'k') {
        e.preventDefault();
        setPalette((open) => !open);
        return;
      }
      // Single-letter shortcuts must never steal typing from a field or the editor.
      const target = e.target as HTMLElement;
      if (e.metaKey || e.ctrlKey || e.altKey || target.closest('input, textarea, select, .cm-editor')) return;
      if (e.key === 't') toggleTheme();
      if (e.key === '?') setPalette(true);
      if (e.key === 'g') pendingG.current = Date.now();
      else if (Date.now() - pendingG.current < 1000) {
        const screen = SCREENS.find((s) => s.key === e.key);
        if (screen) navigate(screen.to);
        pendingG.current = 0;
      }
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [navigate]);

  const commands: Command[] = [
    ...SCREENS.map((s) => ({ label: s.label, hint: `g then ${s.key}`, run: () => navigate(s.to) })),
    { label: 'Switch light or dark theme', hint: 't', run: toggleTheme },
    { label: 'Sign out', run: signOut },
    ...questions.map((q) => ({ label: q.title, hint: `${q.topic} ${q.kind}`, run: () => navigate(`/questions/${q.id}`) })),
  ];

  return (
    <div className="shell">
      <a className="skip" href="#main">Skip to content</a>
      <nav aria-label="Main">
        <p className="brand"><img src="/icon.svg" alt="" width={28} height={28} />PrepPilot</p>
        {SCREENS.map((s) => <NavLink key={s.to} to={s.to} end={s.to === '/'}>{s.label}</NavLink>)}
        <div className="nav-end">
          <button onClick={() => setPalette(true)}>Search <kbd>Ctrl K</kbd></button>
          <button onClick={toggleTheme}>Theme <kbd>T</kbd></button>
          <button onClick={signOut}>Sign out</button>
          <p className="muted">{user?.name}</p>
        </div>
      </nav>
      <main id="main"><Outlet /></main>
      {palette && <CommandPalette commands={commands} onClose={() => setPalette(false)} />}
    </div>
  );
}
