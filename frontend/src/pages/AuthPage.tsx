import { type FormEvent, useState } from 'react';
import { api, ApiError } from '../lib/api';
import { useAuth } from '../lib/auth';
import { radarPath } from '../lib/radar';
import { motion } from 'motion/react';

const DEMO = { email: 'demo@preppilot.dev', password: 'DemoPass123!' };

export default function AuthPage() {
  const { signIn } = useAuth();
  const [mode, setMode] = useState<'login' | 'register' | 'forgot' | 'reset'>('login');
  const [form, setForm] = useState({ name: '', email: '', password: '', code: '' });
  const [error, setError] = useState<ApiError>();
  const [notice, setNotice] = useState('');
  const [busy, setBusy] = useState(false);

  const go = (next: typeof mode, message = '') => { setMode(next); setNotice(message); setError(undefined); };

  // Forgot password: ask for a code by email, then send the code with a new password.
  const recover = async () => {
    setBusy(true);
    setError(undefined);
    try {
      if (mode === 'forgot') {
        const r = await api<{ message: string }>('/auth/forgot-password', { email: form.email });
        go('reset', r.message);
      } else {
        const r = await api<{ message: string }>('/auth/reset-password',
          { email: form.email, code: form.code.trim(), password: form.password });
        setForm({ ...form, password: '', code: '' });
        go('login', r.message);
      }
    } catch (e) {
      setError(e as ApiError);
    }
    setBusy(false);
  };

  const submit = async (path: 'login' | 'register', body: Record<string, string>) => {
    setBusy(true);
    setError(undefined);
    try {
      await signIn(path, body);
    } catch (e) {
      setError(e as ApiError);
      setBusy(false);
    }
  };

  const field = (key: 'name' | 'email' | 'password' | 'code', label: string, type: string, autoComplete: string,
    extra: Record<string, string | number> = {}) => (
    <label>
      {label}
      <input type={type} autoComplete={autoComplete} required value={form[key]} {...extra}
        aria-invalid={Boolean(error?.fields[key])}
        onChange={(e) => setForm({ ...form, [key]: e.target.value })} />
      {error?.fields[key] && <span className="field-error">{error.fields[key]}</span>}
    </label>
  );

  return (
    <div className="auth">
      <section className="pitch">
        <h1>Practise the interview before the interview.</h1>
        <p>Answer coding and CS questions, see exactly what you missed, and pair with a friend in a shared editor.</p>
        <svg viewBox="0 0 300 300" aria-hidden="true">
          {[40, 70, 100].map((l) => <path key={l} className="ring" d={radarPath(Array(8).fill(l), 130, 150)} />)}
          <motion.path className="shape"
            initial={{ d: radarPath(Array(8).fill(8), 130, 150) }}
            animate={{ d: radarPath([86, 62, 74, 92, 58, 70, 44, 66], 130, 150) }}
            transition={{ duration: 1.4, ease: 'easeOut' }} />
        </svg>
      </section>
      <form onSubmit={(e: FormEvent) => {
        e.preventDefault();
        if (mode === 'forgot' || mode === 'reset') recover();
        else submit(mode, mode === 'login' ? { email: form.email, password: form.password } : form);
      }}>
        <h2>{{ login: 'Sign in', register: 'Create your account', forgot: 'Forgot your password?', reset: 'Enter your code' }[mode]}</h2>
        {mode === 'forgot' && <p className="muted">Enter your email and we will send you a 6-digit code.</p>}
        {notice && <p className="notice" role="status">{notice}</p>}
        {mode === 'register' && field('name', 'Name', 'text', 'name')}
        {field('email', 'Email', 'email', 'email')}
        {mode === 'reset' && field('code', '6-digit code', 'text', 'one-time-code',
          { inputMode: 'numeric', pattern: '[0-9]{6}', maxLength: 6 })}
        {mode !== 'forgot' && field('password', mode === 'reset' ? 'New password' : 'Password', 'password',
          mode === 'login' ? 'current-password' : 'new-password')}
        {error && <p className="field-error" role="alert">{error.message}</p>}
        <button className="button primary" disabled={busy}>
          {{ login: 'Sign in', register: 'Create account', forgot: 'Send code', reset: 'Set new password' }[mode]}
        </button>
        {(mode === 'login' || mode === 'register') && (
          <button type="button" className="button" disabled={busy} onClick={() => submit('login', DEMO)}>Try the demo account</button>
        )}
        {mode === 'login' && <button type="button" className="link" onClick={() => go('forgot')}>Forgot password?</button>}
        {mode === 'reset' && <button type="button" className="link" onClick={() => go('forgot')}>Send a new code</button>}
        {(mode === 'forgot' || mode === 'reset')
          ? <button type="button" className="link" onClick={() => go('login')}>Back to sign in</button>
          : <button type="button" className="link" onClick={() => go(mode === 'login' ? 'register' : 'login')}>
              {mode === 'login' ? 'New here? Create an account' : 'Already registered? Sign in'}
            </button>}
      </form>
    </div>
  );
}
