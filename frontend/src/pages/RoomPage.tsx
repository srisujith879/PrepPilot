import { useEffect, useRef, useState } from 'react';
import { Link, useParams } from 'react-router';
import CodeEditor from '../components/CodeEditor';
import { ErrorState, Loading } from '../components/States';
import type { Language, Question, Room } from '../lib/api';
import { useApi } from '../lib/useApi';
import { useRoom } from '../lib/useRoom';

export default function RoomPage() {
  const { code = '' } = useParams();
  const info = useApi<{ room: Room }>(`/rooms/${encodeURIComponent(code)}`);
  if (info.error) return <ErrorState message={info.error} retry={info.reload} />;
  if (!info.data) return <Loading label="Opening room" />;
  return <LiveRoom key={code} room={info.data.room} />;
}

function Prompt({ id }: { id: number }) {
  const { data } = useApi<{ question: Question }>(`/questions/${id}`);
  return data ? (
    <details open>
      <summary>{data.question.title}</summary>
      <p className="pre">{data.question.prompt}</p>
    </details>
  ) : null;
}

function LiveRoom({ room }: { room: Room }) {
  const live = useRoom(room.code);
  const [draft, setDraft] = useState('');
  const [copied, setCopied] = useState(false);
  const log = useRef<HTMLOListElement>(null);

  useEffect(() => { log.current?.scrollTo(0, log.current.scrollHeight); }, [live.messages]);

  if (live.status === 'denied')
    return (
      <div className="state" role="alert">
        <p>{live.problem}</p>
        <Link className="button" to="/rooms">Back to rooms</Link>
      </div>
    );

  const status = { connecting: 'Connecting', live: 'Live', offline: 'Reconnecting. Your edits are kept.' }[live.status];
  return (
    <>
      <div className="room-head">
        <div>
          <h1>{room.title}</h1>
          <p className={`status ${live.status}`} role="status">{status}</p>
        </div>
        <ul className="people" aria-label="In this room">
          {live.people.map((p) => <li key={p.id}>{p.name}</li>)}
        </ul>
        <button className="button" onClick={async () => {
          try { await navigator.clipboard.writeText(location.href); setCopied(true); } catch { setCopied(false); }
        }}>{copied ? 'Link copied' : 'Copy invite link'}</button>
        <code>{room.code}</code>
        <label className="inline">Language
          <select value={live.language} onChange={(e) => live.changeLanguage(e.target.value as Language)}>
            <option value="cpp">C++</option>
            <option value="python">Python</option>
            <option value="javascript">JavaScript</option>
          </select>
        </label>
      </div>
      {live.problem && <p className="field-error" role="alert">{live.problem}</p>}
      <div className="room">
        <section aria-label="Shared editor">
          {live.collab && <CodeEditor collab={live.collab} language={live.language} label="Shared code editor" />}
        </section>
        <aside>
          {room.questionId && <Prompt id={room.questionId} />}
          <h2>Chat</h2>
          <ol className="chat" ref={log} aria-live="polite">
            {live.messages.length === 0 && <li className="muted">No messages yet. Say hello.</li>}
            {live.messages.map((m) => <li key={m.id}><strong>{m.name}</strong> {m.text}</li>)}
          </ol>
          <form className="chat-form" onSubmit={(e) => {
            e.preventDefault();
            if (!draft.trim() || live.status !== 'live') return;
            live.sendChat(draft);
            setDraft('');
          }}>
            <input aria-label="Message" value={draft} maxLength={1000} onChange={(e) => setDraft(e.target.value)} placeholder="Write a message" />
            <button className="button" disabled={live.status !== 'live'}>Send</button>
          </form>
        </aside>
      </div>
    </>
  );
}
