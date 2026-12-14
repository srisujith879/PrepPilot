// Loads data for a screen and exposes loading, error and retry states.
import { useCallback, useEffect, useState } from 'react';
import { api } from './api';

export function useApi<T>(path: string) {
  const [data, setData] = useState<T>();
  const [error, setError] = useState<string>();
  const [version, setVersion] = useState(0);

  useEffect(() => {
    let current = true; // ignore responses that arrive after the screen changed
    setError(undefined);
    setData(undefined);
    api<T>(path).then(
      (result) => current && setData(result),
      (e: Error) => current && setError(e.message),
    );
    return () => { current = false; };
  }, [path, version]);

  return { data, error, reload: useCallback(() => setVersion((v) => v + 1), []) };
}
