import { type FormEvent, useState } from 'react';
import { Link, useNavigate } from 'react-router';
import { Empty, ErrorState, Loading } from '../components/States';
import { api, type Room } from '../lib/api';
import { useApi } from '../lib/useApi';

export default function RoomsPage() {
  const navigate = useNavigate();
  const { data, error, reload } = useApi<{ rooms: Room[] }>('/rooms');
  const [title, setTitle] = useState('');
  const [code, setCode] = useState('');
  const [problem, setProblem] = useState('');

  const create = async (e: FormEvent) => {
    e.preventDefault();
    try {
      const { room } = await api<{ room: Room }>('/rooms', { title });
      navigate(`/rooms/${room.code}`);
    } catch (e) {
      const err = e as Error & { fields?: Record<string, string> };
      setProblem(err.fields?.title ?? err.message);
    }
  };

  return (
    <>
      <h1>Mock interviews</h1>
      <p>Two people, one editor. Create a room and send the code to your partner.</p>
      <div className="room-forms">
        <form onSubmit={create}>
          <label>Room name<input value={title} onChange={(e) => setTitle(e.target.value)} placeholder="Friday DSA round" required /></label>
          <button className="button primary">Create room</button>
        </form>
        <form onSubmit={(e) => { e.preventDefault(); navigate(`/rooms/${code.trim().toUpperCase()}`); }}>
          <label>Room code<input value={code} onChange={(e) => setCode(e.target.value)} placeholder="8 characters" required maxLength={16} /></label>
          <button className="button">Join room</button>
        </form>
      </div>
      {problem && <p className="field-error" role="alert">{problem}</p>}
      <h2>Your rooms</h2>
      {error && <ErrorState message={error} retry={reload} />}
      {!data && !error && <Loading />}
      {data?.rooms.length === 0 && <Empty title="No rooms yet"><p>Rooms you create or join are listed here.</p></Empty>}
      <ul className="rows">
        {data?.rooms.map((r) => (
          <li key={r.code}>
            <Link to={`/rooms/${r.code}`}>
              <span>{r.title}<small>{new Date(r.createdAt * 1000).toLocaleString()}</small></span>
              <code>{r.code}</code>
            </Link>
          </li>
        ))}
      </ul>
    </>
  );
}
