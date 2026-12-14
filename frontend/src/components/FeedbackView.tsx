// Shows one review: score, what worked, what to fix and a better approach.
import { motion } from 'motion/react';
import type { Feedback } from '../lib/api';

export default function FeedbackView({ feedback }: { feedback: Feedback }) {
  const tone = feedback.score >= 70 ? 'good' : 'weak';
  return (
    <motion.section className="feedback" initial={{ opacity: 0, y: 12 }} animate={{ opacity: 1, y: 0 }} aria-live="polite">
      <header>
        <p className={`score ${tone}`}>{feedback.score}<span>/100</span></p>
        <div>
          <h3>{feedback.summary}</h3>
          <p className="muted">
            {feedback.provider === 'offline' ? 'Reviewed offline' : feedback.provider === 'answer-key' ? 'Checked against the answer key' : `Reviewed by ${feedback.provider}`}
          </p>
        </div>
      </header>
      {feedback.notice && <p className="notice">{feedback.notice}</p>}
      {feedback.strengths.length > 0 && (
        <>
          <h4>What worked</h4>
          <ul className="ticks">{feedback.strengths.map((s, i) => <li key={i}>{s}</li>)}</ul>
        </>
      )}
      {feedback.mistakes.length > 0 && (
        <>
          <h4>What to fix</h4>
          <ul className="crosses">{feedback.mistakes.map((s, i) => <li key={i}>{s}</li>)}</ul>
        </>
      )}
      <h4>A stronger approach</h4>
      <p className="pre">{feedback.betterApproach}</p>
    </motion.section>
  );
}
