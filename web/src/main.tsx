import React from 'react';
import ReactDOM from 'react-dom/client';
import '@fontsource/poppins/latin-400.css';
import '@fontsource/poppins/latin-500.css';
import '@fontsource/poppins/latin-600.css';
import '@fontsource/poppins/latin-700.css';
import './styles.css';
import logoUrl from './assets/bambutagger.png';
import App from './App';
import { preloadDisplayLogo } from './components/drawDisplay';
import { FaceBuddyProvider } from './lib/store';

preloadDisplayLogo(logoUrl);

ReactDOM.createRoot(document.getElementById('root')!).render(
  <React.StrictMode>
    <FaceBuddyProvider>
      <App />
    </FaceBuddyProvider>
  </React.StrictMode>,
);
