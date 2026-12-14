// Who is signed in, shared with the whole app through React context.
import { createContext, type ReactNode, useContext, useEffect, useState } from 'react';
import { api, setUnauthorizedHandler, tokenStore, type User } from './api';

interface Auth {
  user: User | null;
  ready: boolean;
  signIn: (path: 'login' | 'register', body: Record<string, string>) => Promise<void>;
  signOut: () => void;
}
const AuthContext = createContext<Auth | null>(null);

export function AuthProvider({ children }: { children: ReactNode }) {
  const [user, setUser] = useState<User | null>(null);
  const [ready, setReady] = useState(!tokenStore.get());

  const signOut = () => { tokenStore.set(null); setUser(null); };

  useEffect(() => {
    setUnauthorizedHandler(signOut);
    if (!tokenStore.get()) return;
    api<{ user: User }>('/auth/me')
      .then((r) => setUser(r.user))
      .catch(() => {})
      .finally(() => setReady(true));
  }, []);

  const signIn: Auth['signIn'] = async (path, body) => {
    const result = await api<{ token: string; user: User }>(`/auth/${path}`, body);
    tokenStore.set(result.token);
    setUser(result.user);
  };

  return <AuthContext.Provider value={{ user, ready, signIn, signOut }}>{children}</AuthContext.Provider>;
}

export function useAuth() {
  const value = useContext(AuthContext);
  if (!value) throw new Error('useAuth must be used inside AuthProvider');
  return value;
}
