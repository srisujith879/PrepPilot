import { motion } from 'motion/react';
import { Link } from 'react-router';
import SkillRadar from '../components/SkillRadar';
import { Empty, ErrorState, Loading } from '../components/States';
import type { Attempt, Dashboard } from '../lib/api';
import { useAuth } from '../lib/auth';
import { useApi } from '../lib/useApi';

export default function DashboardPage() {
  const { user } = useAuth();
  const offset = -new Date().getTimezoneOffset(); // minutes east of UTC, so streaks use local days
  const stats = useApi<Dashboard>(`/dashboard?tzOffset=${offset}`);
  const history = useApi<{ attempts: Attempt[] }>('/attempts');

  if (stats.error) return <ErrorState message={stats.error} retry={stats.reload} />;
  if (!stats.data) return <Loading label="Loading your progress" />;
  const d = stats.data;

  return (
    <>
      <h1>{d.currentStreak > 0 ? `${d.currentStreak}-day streak, ${user?.name.split(' ')[0]}.` : `Welcome, ${user?.name.split(' ')[0]}.`}</h1>
      {d.totalAttempts === 0 ? (
        <Empty title="Your radar is blank for now">
          <p>Answer one question and your first skill appears here.</p>
          <Link className="button primary" to="/questions">Pick a question</Link>
        </Empty>
      ) : (
        <>
          <p className="summary">
            <strong>{d.solved}</strong> of {d.totalQuestions} questions passed, <strong>{d.accuracy}%</strong> of {d.totalAttempts} attempts scored 70 or more. Longest streak: {d.longestStreak} days.
          </p>
          <div className="dashboard">
            <section className="panel" aria-label="Skills">
              <SkillRadar radar={d.radar} />
            </section>
            <div>
              <section>
                <h2>Practise next</h2>
                {d.suggestions.length === 0 ? <p className="muted">Every skill is at 70 or above. Try a hard question.</p> : (
                  <ul className="rows">
                    {d.suggestions.map((s) => (
                      <li key={s.skill}>
                        <Link to={`/questions/${s.questionId}`}>
                          <span>{s.questionTitle}<small>{s.skill}, {s.mastery ? `${s.mastery}/100 so far` : 'not tried yet'}</small></span>
                        </Link>
                      </li>
                    ))}
                  </ul>
                )}
              </section>
              <section>
                <h2>Accuracy by topic</h2>
                {d.topics.map((t) => (
                  <div className="bar" key={t.topic}>
                    <span>{t.topic}</span>
                    <div role="meter" aria-label={`${t.topic} accuracy`} aria-valuemin={0} aria-valuemax={100} aria-valuenow={t.accuracy}>
                      <motion.i initial={{ width: 0 }} animate={{ width: `${t.accuracy}%` }} className={t.accuracy < 70 ? 'weak' : ''} />
                    </div>
                    <span>{t.attempts ? `${t.accuracy}%` : 'none'}</span>
                  </div>
                ))}
              </section>
            </div>
          </div>
          <section>
            <h2>Last 12 weeks</h2>
            <div className="heatmap" role="img" aria-label={`You practised on ${d.activity.filter((a) => a.count).length} of the last 84 days`}>
              {d.activity.map((a) => (
                <i key={a.daysAgo} data-level={Math.min(4, a.count)} title={`${a.count} attempts, ${a.daysAgo} days ago`} />
              ))}
            </div>
          </section>
          <section>
            <h2>Recent attempts</h2>
            {history.error && <ErrorState message={history.error} retry={history.reload} />}
            <ul className="rows">
              {history.data?.attempts.slice(0, 6).map((a) => (
                <li key={a.id}>
                  <Link to={`/questions/${a.questionId}`}>
                    <span>{a.questionTitle}<small>{a.topic}, {new Date(a.createdAt * 1000).toLocaleDateString()}</small></span>
                    <b className={a.score !== null && a.score >= 70 ? 'good' : 'weak'}>{a.score ?? 'reviewing'}</b>
                  </Link>
                </li>
              ))}
            </ul>
          </section>
        </>
      )}
    </>
  );
}
