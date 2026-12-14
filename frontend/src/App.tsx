import { MotionConfig } from 'motion/react';
import { lazy, Suspense } from 'react';
import { BrowserRouter, Navigate, Route, Routes } from 'react-router';
import Layout from './components/Layout';
import { Loading } from './components/States';
import { AuthProvider, useAuth } from './lib/auth';
import AuthPage from './pages/AuthPage';
import DashboardPage from './pages/DashboardPage';
import QuestionsPage from './pages/QuestionsPage';
import RoomsPage from './pages/RoomsPage';

// The code editor is large, so these screens are downloaded only when first opened.
const QuestionPage = lazy(() => import('./pages/QuestionPage'));
const RoomPage = lazy(() => import('./pages/RoomPage'));

function Screens() {
  const { user, ready } = useAuth();
  if (!ready) return <Loading label="Signing you in" />;
  if (!user) return <AuthPage />; // the URL is kept, so an invite link works after signing in
  return (
    <Suspense fallback={<Loading />}>
      <Routes>
        <Route element={<Layout />}>
          <Route index element={<DashboardPage />} />
          <Route path="questions" element={<QuestionsPage />} />
          <Route path="questions/:id" element={<QuestionPage />} />
          <Route path="rooms" element={<RoomsPage />} />
          <Route path="rooms/:code" element={<RoomPage />} />
          <Route path="*" element={<Navigate to="/" replace />} />
        </Route>
      </Routes>
    </Suspense>
  );
}

export default function App() {
  return (
    <MotionConfig reducedMotion="user">
      <AuthProvider>
        <BrowserRouter>
          <Screens />
        </BrowserRouter>
      </AuthProvider>
    </MotionConfig>
  );
}
