// CodeMirror wrapper. Works alone (value/onChange) or collaboratively (a Yjs text).
import { indentWithTab } from '@codemirror/commands';
import { cpp } from '@codemirror/lang-cpp';
import { javascript } from '@codemirror/lang-javascript';
import { python } from '@codemirror/lang-python';
import { sql } from '@codemirror/lang-sql';
import { HighlightStyle, syntaxHighlighting } from '@codemirror/language';
import { Compartment, EditorState, type Extension, Prec } from '@codemirror/state';
import { EditorView, keymap } from '@codemirror/view';
import { tags } from '@lezer/highlight';
import { basicSetup } from 'codemirror';
import { useEffect, useRef } from 'react';
import { yCollab, yUndoManagerKeymap } from 'y-codemirror.next';
import type { Awareness } from 'y-protocols/awareness';
import * as Y from 'yjs';

export type EditorLanguage = 'cpp' | 'python' | 'javascript' | 'sql';
const MAX_CHARS = 50_000;
const languages: Record<EditorLanguage, () => Extension> = { cpp, python, javascript, sql };

// Colours come from CSS variables, so the editor follows light and dark mode.
const highlight = HighlightStyle.define([
  { tag: [tags.keyword, tags.modifier], color: 'var(--code-keyword)' },
  { tag: [tags.string, tags.character], color: 'var(--code-string)' },
  { tag: [tags.number, tags.bool, tags.null], color: 'var(--code-number)' },
  { tag: [tags.typeName, tags.className], color: 'var(--code-type)' },
  { tag: tags.comment, color: 'var(--muted)', fontStyle: 'italic' },
]);

interface Props {
  language: EditorLanguage;
  label: string;
  value?: string;
  onChange?: (value: string) => void;
  onSubmit?: () => void;
  collab?: { text: Y.Text; awareness: Awareness };
}

export default function CodeEditor({ language, label, value = '', onChange, onSubmit, collab }: Props) {
  const host = useRef<HTMLDivElement>(null);
  const view = useRef<EditorView>(null);
  const languageSlot = useRef(new Compartment());
  const callbacks = useRef({ onChange, onSubmit });
  callbacks.current = { onChange, onSubmit };

  useEffect(() => {
    const extensions: Extension[] = [
      Prec.highest(keymap.of([{ key: 'Mod-Enter', run: () => { callbacks.current.onSubmit?.(); return true; } }])),
      basicSetup,
      keymap.of([indentWithTab]),
      syntaxHighlighting(highlight),
      languageSlot.current.of(languages[language]()),
      EditorView.contentAttributes.of({ 'aria-label': label }),
      EditorState.changeFilter.of((tr) => tr.newDoc.length <= MAX_CHARS),
      EditorView.updateListener.of((u) => { if (u.docChanged) callbacks.current.onChange?.(u.state.doc.toString()); }),
    ];
    if (collab) {
      const undoManager = new Y.UndoManager(collab.text);
      extensions.push(Prec.high(keymap.of(yUndoManagerKeymap)), yCollab(collab.text, collab.awareness, { undoManager }));
    }
    view.current = new EditorView({
      parent: host.current!,
      state: EditorState.create({ doc: collab ? collab.text.toString() : value, extensions }),
    });
    return () => view.current?.destroy();
    // The editor is rebuilt only when the shared document changes; `value` is its initial text.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [collab]);

  useEffect(() => {
    view.current?.dispatch({ effects: languageSlot.current.reconfigure(languages[language]()) });
  }, [language]);

  return <div className="editor" ref={host} />;
}
