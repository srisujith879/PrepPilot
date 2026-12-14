import { Link, useSearchParams } from 'react-router';
import { Empty, ErrorState, Loading } from '../components/States';
import type { Question } from '../lib/api';
import { useApi } from '../lib/useApi';

const FILTERS = { topic: ['DSA', 'OOP', 'DBMS', 'OS'], kind: ['coding', 'written', 'mcq'], difficulty: ['easy', 'medium', 'hard'] };
const KIND_LABEL = { coding: 'Coding', written: 'Written', mcq: 'Multiple choice' };

export default function QuestionsPage() {
  // Filters live in the URL, so a filtered list can be bookmarked or shared.
  const [params, setParams] = useSearchParams();
  const { data, error, reload } = useApi<{ questions: Question[] }>(`/questions?${params}`);

  return (
    <>
      <h1>Questions</h1>
      <div className="filters">
        {Object.entries(FILTERS).map(([name, values]) => (
          <label key={name}>
            {name[0].toUpperCase() + name.slice(1)}
            <select value={params.get(name) ?? ''} onChange={(e) => {
              const next = new URLSearchParams(params);
              if (e.target.value) next.set(name, e.target.value);
              else next.delete(name);
              setParams(next);
            }}>
              <option value="">All</option>
              {values.map((v) => <option key={v} value={v}>{name === 'kind' ? KIND_LABEL[v as Question['kind']] : v}</option>)}
            </select>
          </label>
        ))}
      </div>
      {error && <ErrorState message={error} retry={reload} />}
      {!data && !error && <Loading label="Loading questions" />}
      {data?.questions.length === 0 && (
        <Empty title="No question matches these filters">
          <button className="button" onClick={() => setParams({})}>Clear filters</button>
        </Empty>
      )}
      <ul className="rows">
        {data?.questions.map((q) => (
          <li key={q.id}>
            <Link to={`/questions/${q.id}`}>
              <span>{q.title}<small>{q.skill}, {KIND_LABEL[q.kind].toLowerCase()}, {q.difficulty}</small></span>
              {q.bestScore == null ? <b className="muted">new</b> : <b className={q.bestScore >= 70 ? 'good' : 'weak'}>{q.bestScore}</b>}
            </Link>
          </li>
        ))}
      </ul>
    </>
  );
}
