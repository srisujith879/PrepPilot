import { cleanup, fireEvent, render, screen, waitFor } from '@testing-library/react';
import { afterEach, describe, expect, it, vi } from 'vitest';
import * as Y from 'yjs';
import CommandPalette from './components/CommandPalette';
import FeedbackView from './components/FeedbackView';
import { api, ApiError } from './lib/api';
import { AuthProvider } from './lib/auth';
import { fromBase64, toBase64 } from './lib/base64';
import AuthPage from './pages/AuthPage';
import { point, radarPath } from './lib/radar';

afterEach(() => {
  cleanup();
  vi.unstubAllGlobals();
});

describe('radar geometry', () => {
  it('starts at the top and goes clockwise', () => {
    expect(point(0, 4, 10, 100)).toEqual([100, 90]);
    expect(point(1, 4, 10, 100)[0]).toBeCloseTo(110);
  });
  it('clamps values to 0..100', () => {
    expect(radarPath([500, -5, 100, 0], 10, 0)).toBe(radarPath([100, 0, 100, 0], 10, 0));
  });
});

describe('shared editing protocol', () => {
  it('round-trips large binary updates', () => {
    const bytes = Uint8Array.from({ length: 100_000 }, (_, i) => i % 256);
    expect(fromBase64(toBase64(bytes))).toEqual(bytes);
  });
  it('converges when two people type at the same time', () => {
    const a = new Y.Doc();
    const b = new Y.Doc();
    a.getText('code').insert(0, 'int a;');
    b.getText('code').insert(0, 'int b;');
    const fromA = toBase64(Y.encodeStateAsUpdate(a));
    const fromB = toBase64(Y.encodeStateAsUpdate(b));
    Y.applyUpdate(a, fromBase64(fromB));
    Y.applyUpdate(b, fromBase64(fromA));
    Y.applyUpdate(b, fromBase64(fromA)); // applying twice changes nothing
    expect(a.getText('code').toString()).toBe(b.getText('code').toString());
    expect(a.getText('code').length).toBe(12);
  });
});

describe('api client', () => {
  it('turns server errors into messages with field details', async () => {
    vi.stubGlobal('fetch', async () => new Response(
      JSON.stringify({ error: { message: 'Check the fields.', fields: { email: 'Bad.' } } }), { status: 422 }));
    const error: ApiError = await api<never>('/auth/register', {}).catch((e) => e);
    expect(error).toBeInstanceOf(ApiError);
    expect(error.fields.email).toBe('Bad.');
  });
  it('explains a network failure', async () => {
    vi.stubGlobal('fetch', async () => { throw new TypeError('offline'); });
    await expect(api('/health')).rejects.toThrow('Cannot reach the server');
  });
});

describe('command palette', () => {
  it('filters and runs a command from the keyboard', () => {
    const run = vi.fn();
    const close = vi.fn();
    render(<CommandPalette onClose={close} commands={[{ label: 'Dashboard', run: vi.fn() }, { label: 'Questions', run }]} />);
    const input = screen.getByRole('combobox');
    fireEvent.change(input, { target: { value: 'quest' } });
    expect(screen.getAllByRole('option')).toHaveLength(1);
    fireEvent.keyDown(input, { key: 'Enter' });
    expect(run).toHaveBeenCalledOnce();
    expect(close).toHaveBeenCalledOnce();
  });
});

describe('feedback view', () => {
  it('shows the score and renders model text as plain text', () => {
    render(<FeedbackView feedback={{
      score: 42, summary: 'Needs work.', strengths: [], mistakes: ['<img src=x onerror=alert(1)>'],
      betterApproach: 'Use a map.', provider: 'offline', notice: '',
    }} />);
    expect(screen.getByText('42')).toBeTruthy();
    expect(screen.getByText('<img src=x onerror=alert(1)>')).toBeTruthy();
    expect(document.querySelector('img')).toBeNull();
  });
});

describe('forgot password screens', () => {
  it('asks for a code, then sets the new password and returns to sign in', async () => {
    const calls: { url: string; body: unknown }[] = [];
    vi.stubGlobal('fetch', async (url: string, init: RequestInit) => {
      calls.push({ url, body: JSON.parse(String(init.body)) });
      const message = url.endsWith('forgot-password') ? 'We sent a code.' : 'Password updated. You can sign in now.';
      return new Response(JSON.stringify({ message }), { status: 200 });
    });
    render(<AuthProvider><AuthPage /></AuthProvider>);

    fireEvent.click(screen.getByText('Forgot password?'));
    fireEvent.change(screen.getByLabelText('Email'), { target: { value: 'a@b.co' } });
    fireEvent.click(screen.getByText('Send code'));
    await screen.findByText('We sent a code.');
    expect(calls[0]).toEqual({ url: '/api/auth/forgot-password', body: { email: 'a@b.co' } });

    fireEvent.change(screen.getByLabelText('6-digit code'), { target: { value: '123456' } });
    fireEvent.change(screen.getByLabelText('New password'), { target: { value: 'Brand-new-1' } });
    fireEvent.click(screen.getByText('Set new password'));
    await waitFor(() => expect(screen.getByText('Password updated. You can sign in now.')).toBeTruthy());
    expect(calls[1]).toEqual({
      url: '/api/auth/reset-password', body: { email: 'a@b.co', code: '123456', password: 'Brand-new-1' } });
    expect(screen.getByRole('heading', { name: 'Sign in' })).toBeTruthy();
  });
});
