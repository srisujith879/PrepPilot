// Connects one shared Yjs document to the room's WebSocket, and reconnects if it drops.
import { useEffect, useRef, useState } from 'react';
import { applyAwarenessUpdate, Awareness, encodeAwarenessUpdate, removeAwarenessStates } from 'y-protocols/awareness';
import * as Y from 'yjs';
import { type Language, tokenStore } from './api';
import { fromBase64, toBase64 } from './base64';

export interface Person { id: number; name: string }
export interface Message { id: number; userId: number; name: string; text: string }
export type Status = 'connecting' | 'live' | 'offline' | 'denied';

const COLORS = ['#2f4bd8', '#c2255c', '#0f7b5f', '#9a5b00'];

export function useRoom(code: string) {
  const [collab, setCollab] = useState<{ text: Y.Text; awareness: Awareness }>();
  const [status, setStatus] = useState<Status>('connecting');
  const [problem, setProblem] = useState('');
  const [people, setPeople] = useState<Person[]>([]);
  const [messages, setMessages] = useState<Message[]>([]);
  const [language, setLanguage] = useState<Language>('cpp');
  const socketRef = useRef<WebSocket>(null);

  const send = (message: object) => {
    if (socketRef.current?.readyState === WebSocket.OPEN) socketRef.current.send(JSON.stringify(message));
  };

  useEffect(() => {
    const doc = new Y.Doc();
    const awareness = new Awareness(doc);
    setCollab({ text: doc.getText('code'), awareness });

    let closed = false;
    let joined = false;
    let unsent = false; // edits made while disconnected
    let retry = 0;
    let timer: number | undefined;

    const onDocUpdate = (update: Uint8Array, origin: unknown) => {
      if (origin === 'remote') return;
      if (joined) send({ type: 'update', data: toBase64(update) });
      else unsent = true;
    };
    const sendAwareness = () => send({ type: 'awareness', data: toBase64(encodeAwarenessUpdate(awareness, [doc.clientID])) });
    const onAwareness = (_: unknown, origin: unknown) => { if (origin !== 'remote' && joined) sendAwareness(); };
    doc.on('update', onDocUpdate);
    awareness.on('update', onAwareness);

    const connect = () => {
      setStatus('connecting');
      const protocol = location.protocol === 'https:' ? 'wss' : 'ws';
      const socket = new WebSocket(`${protocol}://${location.host}/ws/room?code=${encodeURIComponent(code)}`);
      socketRef.current = socket;
      socket.onopen = () => socket.send(JSON.stringify({ type: 'auth', token: tokenStore.get() }));
      socket.onmessage = (event) => {
        const m = JSON.parse(event.data);
        if (m.type === 'joined') {
          joined = true;
          retry = 0;
          m.updates.forEach((u: string) => Y.applyUpdate(doc, fromBase64(u), 'remote'));
          // CRDT merges are idempotent, so sending the whole state after a drop is safe.
          if (unsent) send({ type: 'update', data: toBase64(Y.encodeStateAsUpdate(doc)) });
          unsent = false;
          const color = COLORS[m.you.id % COLORS.length];
          awareness.setLocalStateField('user', { name: m.you.name, color, colorLight: `${color}33` });
          setMessages(m.chat);
          setLanguage(m.language);
          setStatus('live');
        } else if (m.type === 'update') {
          Y.applyUpdate(doc, fromBase64(m.data), 'remote');
        } else if (m.type === 'awareness') {
          applyAwarenessUpdate(awareness, fromBase64(m.data), 'remote');
        } else if (m.type === 'presence') {
          setPeople(m.users);
          sendAwareness(); // so a newcomer sees our cursor at once
        } else if (m.type === 'chat') {
          setMessages((list) => [...list, m.message]);
        } else if (m.type === 'language') {
          setLanguage(m.value);
        } else if (m.type === 'error') {
          setProblem(m.message);
        }
      };
      socket.onclose = (event) => {
        joined = false;
        const others = [...awareness.getStates().keys()].filter((id) => id !== doc.clientID);
        removeAwarenessStates(awareness, others, 'remote');
        setPeople([]);
        if (closed) return;
        if (event.code === 1008) { // the server refused us; retrying would not help
          setProblem(event.reason || 'You cannot join this room.');
          setStatus('denied');
          return;
        }
        setStatus('offline');
        timer = window.setTimeout(connect, Math.min(10000, 500 * 2 ** retry++));
      };
    };
    connect();

    return () => {
      closed = true;
      window.clearTimeout(timer);
      socketRef.current?.close();
      awareness.destroy();
      doc.destroy();
    };
  }, [code]);

  return {
    collab, status, problem, people, messages, language,
    sendChat: (text: string) => send({ type: 'chat', text }),
    changeLanguage: (value: Language) => send({ type: 'language', value }),
  };
}
