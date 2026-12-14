// Every call to the backend goes through `api`, so errors are handled in one place.
export type Topic = 'DSA' | 'OOP' | 'DBMS' | 'OS';
export interface User { id: number; email: string; name: string }
export interface Question {
  id: number; topic: Topic; skill: string; kind: 'mcq' | 'written' | 'coding';
  difficulty: 'easy' | 'medium' | 'hard'; title: string; prompt: string;
  options: string[]; starterCode: string; bestScore?: number | null;
}
export interface Feedback {
  score: number; summary: string; strengths: string[]; mistakes: string[];
  betterApproach: string; provider: string; notice: string;
}
export interface Attempt {
  id: number; questionId: number; questionTitle: string; topic: Topic;
  status: 'pending' | 'done'; answer: string; createdAt: number;
  score: number | null; feedback: Feedback | null; correctOption?: number;
}
export interface Room { code: string; title: string; language: Language; createdAt: number; questionId: number | null }
export type Language = 'cpp' | 'python' | 'javascript';
export interface Dashboard {
  totalAttempts: number; accuracy: number; currentStreak: number; longestStreak: number;
  solved: number; totalQuestions: number;
  topics: { topic: Topic; attempts: number; accuracy: number }[];
  radar: { skills: string[]; values: number[]; history: { daysAgo: number; values: number[] }[] };
  suggestions: { skill: string; mastery: number; questionId: number; questionTitle: string }[];
  activity: { daysAgo: number; count: number }[];
}

export class ApiError extends Error {
  constructor(public status: number, message: string, public fields: Record<string, string> = {}) {
    super(message);
  }
}

const TOKEN_KEY = 'preppilot.token';
export const tokenStore = {
  get(): string | null {
    try { return localStorage.getItem(TOKEN_KEY); } catch { return null; }
  },
  set(token: string | null) {
    try {
      if (token) localStorage.setItem(TOKEN_KEY, token);
      else localStorage.removeItem(TOKEN_KEY);
    } catch { /* private mode: the session simply will not be remembered */ }
  },
};

let onUnauthorized = () => {};
export const setUnauthorizedHandler = (handler: () => void) => { onUnauthorized = handler; };

export async function api<T>(path: string, body?: unknown): Promise<T> {
  const token = tokenStore.get();
  let res: Response;
  try {
    res = await fetch(`/api${path}`, {
      method: body === undefined ? 'GET' : 'POST',
      headers: {
        ...(body !== undefined && { 'Content-Type': 'application/json' }),
        ...(token && { Authorization: `Bearer ${token}` }),
      },
      body: body === undefined ? undefined : JSON.stringify(body),
    });
  } catch {
    throw new ApiError(0, 'Cannot reach the server. Check that it is running, then try again.');
  }
  const data = await res.json().catch(() => null);
  if (!res.ok) {
    if (res.status === 401 && token) onUnauthorized();
    throw new ApiError(res.status, data?.error?.message ?? `Request failed (${res.status}).`, data?.error?.fields);
  }
  return data as T;
}
