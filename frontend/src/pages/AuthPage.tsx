import { type FormEvent, useState } from 'react';
import { ApiError } from '../lib/api';
import { useAuth } from '../lib/auth';
import { radarPath } from '../lib/radar';
import { motion } from 'motion/react';

const DEMO = { email: 'demo@preppilot.dev', password: 'DemoPass123!' };

export default function AuthPage() {
  const { signIn } = useAuth();
  const [mode, setMode] = useState<'login' | 'register'>('login');
  const [form, setForm] = useState({ name: '', email: '', password: '' });
  const [error, setError] = useState<ApiError>();
  const [busy, setBusy] = useState(false);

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

  const field = (key: 'name' | 'email' | 'password', label: string, type: string, autoComplete: string) => (
    <label>
      {label}
      <input type={type} autoComplete={autoComplete} required value={form[key]}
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
        submit(mode, mode === 'login' ? { email: form.email, password: form.password } : form);
      }}>
        <h2>{mode === 'login' ? 'Sign in' : 'Create your account'}</h2>
        {mode === 'register' && field('name', 'Name', 'text', 'name')}
        {field('email', 'Email', 'email', 'email')}
        {field('password', 'Password', 'password', mode === 'login' ? 'current-password' : 'new-password')}
        {error && <p className="field-error" role="alert">{error.message}</p>}
        <button className="button primary" disabled={busy}>{mode === 'login' ? 'Sign in' : 'Create account'}</button>
        <button type="button" className="button" disabled={busy} onClick={() => submit('login', DEMO)}>Try the demo account</button>
        <button type="button" className="link" onClick={() => { setMode(mode === 'login' ? 'register' : 'login'); setError(undefined); }}>
          {mode === 'login' ? 'New here? Create an account' : 'Already registered? Sign in'}
        </button>
      </form>
    </div>
  );
}
