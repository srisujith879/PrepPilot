import { useEffect, useState } from 'react';
import { useNavigate, useParams } from 'react-router';
import CodeEditor from '../components/CodeEditor';
import FeedbackView from '../components/FeedbackView';
import { ErrorState, Loading } from '../components/States';
import { api, type Attempt, type Question } from '../lib/api';
import { useApi } from '../lib/useApi';

export default function QuestionPage() {
  const { id } = useParams();
  const { data, error, reload } = useApi<{ question: Question }>(`/questions/${id}`);
  if (error) return <ErrorState message={error} retry={reload} />;
  if (!data) return <Loading label="Loading question" />;
  // `key` resets the answer and feedback when moving to another question.
  return <Practice key={data.question.id} question={data.question} />;
}

function Practice({ question }: { question: Question }) {
  const navigate = useNavigate();
  const [answer, setAnswer] = useState(question.starterCode);
  const [choice, setChoice] = useState<number>();
  const [attempt, setAttempt] = useState<Attempt>();
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);
  const pending = attempt?.status === 'pending';

  // The review runs on the server in the background; check until it is ready.
  useEffect(() => {
    if (!attempt || attempt.status !== 'pending') return;
    const timer = window.setTimeout(async () => {
      try {
        setAttempt((await api<{ attempt: Attempt }>(`/attempts/${attempt.id}`)).attempt);
        setError('');
      } catch (e) {
        setError((e as Error).message);
        setAttempt({ ...attempt }); // try again on the next tick
      }
    }, 1500);
    return () => window.clearTimeout(timer);
  }, [attempt]);

  const submit = async () => {
    if (busy || pending) return;
    if (question.kind === 'mcq' && choice === undefined) return setError('Choose an option first.');
    setBusy(true);
    setError('');
    try {
      const body = question.kind === 'mcq' ? { choice } : { answer };
      setAttempt((await api<{ attempt: Attempt }>(`/questions/${question.id}/attempts`, body)).attempt);
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  };

  const startRoom = async () => {
    try {
      const { room } = await api<{ room: { code: string } }>('/rooms', { title: question.title, questionId: question.id });
      navigate(`/rooms/${room.code}`);
    } catch (e) {
      setError((e as Error).message);
    }
  };

  return (
    <div className="practice">
      <section>
        <h1>{question.title}</h1>
        <p className="muted">{question.topic}, {question.skill}, {question.difficulty}</p>
        <p className="pre prompt">{question.prompt}</p>
        <button className="button" onClick={startRoom}>Practise this with a partner</button>
      </section>
      <section>
        <form onSubmit={(e) => { e.preventDefault(); submit(); }}>
          {question.kind === 'mcq' && (
            <fieldset>
              <legend>Choose one</legend>
              {question.options.map((option, i) => (
                <label key={i} className={`option ${attempt && i === attempt.correctOption ? 'correct' : ''}`}>
                  <input type="radio" name="choice" checked={choice === i} onChange={() => { setChoice(i); setAttempt(undefined); }} />
                  {option}
                </label>
              ))}
            </fieldset>
          )}
          {question.kind === 'coding' && (
            <>
              <CodeEditor language={question.topic === 'DBMS' ? 'sql' : 'cpp'} label="Your solution" value={answer} onChange={setAnswer} onSubmit={submit} />
              <p className="muted">Your code is reviewed, not executed. Press Esc then Tab to leave the editor.</p>
            </>
          )}
          {question.kind === 'written' && (
            <label>
              Your answer
              <textarea rows={12} maxLength={10000} value={answer} onChange={(e) => setAnswer(e.target.value)}
                placeholder="Explain it as you would to an interviewer, with an example."
                onKeyDown={(e) => { if ((e.metaKey || e.ctrlKey) && e.key === 'Enter') submit(); }} />
            </label>
          )}
          {error && <p className="field-error" role="alert">{error}</p>}
          <button className="button primary" disabled={busy || pending}>
            Get feedback {question.kind !== 'mcq' && <kbd>Ctrl Enter</kbd>}
          </button>
        </form>
        {pending && <Loading label="Reviewing your answer. A detailed review can take up to a minute." />}
        {attempt?.feedback && <FeedbackView feedback={attempt.feedback} />}
      </section>
    </div>
  );
}
