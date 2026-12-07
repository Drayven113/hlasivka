// Bridge between the UI and the C++ engine.
// Inside the app it speaks JUCE's frontend protocol; in a plain browser it uses a mock so the UI can be developed standalone.
const hasJuce = typeof window !== 'undefined' && window.__JUCE__ !== undefined;

async function makeNative() {
  const { getNativeFunction } = await import('./juce/index.js');
  const fn = getNativeFunction('hlas');
  return {
    call: (method, args = {}) => fn(method, args),
    on: (event, cb) => window.__JUCE__.backend.addEventListener(event, cb),
  };
}

function makeMock() {
  const listeners = new Map();
  const handlers = {
    ping: () => ({ ok: true, version: 'mock' }),
  };
  return {
    call: async (method, args = {}) => {
      const h = handlers[method];
      return h ? h(args) : { ok: false, error: 'unknown method: ' + method };
    },
    on: (event, cb) => {
      if (!listeners.has(event)) listeners.set(event, []);
      listeners.get(event).push(cb);
    },
    // Dev helper: window.hlas.mockEmit('meters', {...}) from the console.
    mockEmit: (event, payload) => (listeners.get(event) || []).forEach((cb) => cb(payload)),
  };
}

window.hlas = hasJuce ? await makeNative() : makeMock();
export default window.hlas;
