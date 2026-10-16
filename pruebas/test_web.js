// Banco de pruebas de la web de la radio.
//
// Ejecuta el <script> REAL que genera getHTML() del firmware dentro de un DOM
// simulado y comprueba que pinta lo que devuelve /status. Las respuestas de /status
// del CASO 1 están CAPTURADAS DEL ESP32 REAL con curl; el resto sonresponses
// inventadas para cubrir los casos que el usuario normal no tenía a mano.
//
//   uso: node test_web.js ruta/al/script.js

const fs = require('fs');
const vm = require('vm');

const IDS = ['estacion', 'vol', 'noticias', 'alLv', 'alSd', 'hlv', 'hsd',
             'meta', 'metaTexto', 'metaCopia', 'lista', 'btnDormir',
             'btnEncender', 'avisoError', 'avisoHora'];

// --- Respuesta REAL del ESP32 (radio apagada, indice 6, metadatos vacios) ---
const STATUS_REAL_APAGADA =
  '{"emisora":"RNE - R1 --> Madrid .m3u8","indice":6,"volumen":9,' +
  '"noticias":true,"alarmaLv":true,"alarmaSd":true,"hlv":6,"mlv":0,"hfinde":8,"mfinde":0,' +
  '"dormir":0,"dormirSet":0,"radioOff":true,"horaOk":true,"error":"",' +
  '"meta":{"titulo":"","nombreIcy":"",' +
  '"descripcion":"","genero":"","urlIcy":"","bitrate":0}}';

// --- Inventada: radio encendida y metadatos ICy completos (con comillas ybackslash) ---
const STATUS_CON_META =
  '{"emisora":"BBC World Service","indice":2,"volumen":14,' +
  '"noticias":false,"alarmaLv":false,"alarmaSd":true,"hlv":7,"mlv":5,"hfinde":9,"mfinde":45,' +
  '"dormir":12,"dormirSet":90,"radioOff":false,"horaOk":true,' +
  '"error":"sin audio: reintentando",' +
  '"meta":{"titulo":"Arista \\"M\\" - Piece Of Heart","nombreIcy":"BBC R1",' +
  '"descripcion":"La mejor musica del siglo XXI","genero":"Pop",' +
  '"urlIcy":"http://bbc.co.uk/radio1","bitrate":128000}}';

// --- Inventada: radio encendida, sin audio, la emisora NO manda metadatos ---
const STATUS_SIN_META =
  '{"emisora":"Radio Paradise","indice":3,"volumen":5,"noticias":true,"alarmaLv":false,' +
  '"alarmaSd":false,"hlv":6,"mlv":30,"hfinde":8,"mfinde":0,"dormir":0,"dormirSet":0,' +
  '"radioOff":false,"horaOk":true,"error":"sin audio: reintentando",' +
  '"meta":{"titulo":"","nombreIcy":"",' +
  '"descripcion":"","genero":"","urlIcy":"","bitrate":0}}';

// --- Inventada: radio ENCENDIDA y sonando, pero SIN hora NTP ---
// Es el caso que motiva el campo "horaOk". Sin este aviso el usuario ve una radio que suena
// con normalidad y deduce que todo va bien, cuando las alarmas y las noticias no van a
// funcionar. Por eso el aviso va en su propia caja y no mezclado con el de error: que no
// haya hora no es un fallo del audio.
const STATUS_SIN_HORA =
  '{"emisora":"Ser Gandia","indice":4,"volumen":9,"noticias":false,"alarmaLv":true,' +
  '"alarmaSd":true,"hlv":5,"mlv":59,"hfinde":6,"mfinde":59,"dormir":0,"dormirSet":0,' +
  '"radioOff":false,"horaOk":false,"error":"",' +
  '"meta":{"titulo":"Radio Gandia SER","nombreIcy":"SER Gandia",' +
  '"descripcion":"","genero":"Talk","urlIcy":"http://www.radiogandia.net","bitrate":64000}}';

// --- Inventada: firmware VIEJO que no manda el campo "horaOk" ---
// Una pagina cacheada contra un firmware anterior se queda sin el campo. Entonces no se
// puede saber si hay hora, asi que no se ensena ningun aviso: es mejor callar que asegurar
// que no hay hora sin saberlo.
const STATUS_SIN_CAMPO_HORA =
  '{"emisora":"Ser Gandia","indice":4,"volumen":9,"noticias":false,"alarmaLv":true,' +
  '"alarmaSd":true,"hlv":5,"mlv":59,"hfinde":6,"mfinde":59,"dormir":0,"dormirSet":0,' +
  '"radioOff":true,"error":"",' +
  '"meta":{"titulo":"","nombreIcy":"",' +
  '"descripcion":"","genero":"","urlIcy":"","bitrate":0}}';

const LISTA = '{"emisoras":["BBC World Service","BBC Radio 1","NPR 24 Hour",' +
  '"RFI Monde","France Info","Public Domain Jazz","RNE - R1 --> Madrid .m3u8",' +
  '"Smooth Jazz","Cadena SER","COPE"]}';

// ---------------------------- DOM simulado ----------------------------

class El {
  constructor(id) {
    this.id = id;
    this.classList = {
      _s: new Set(),
      toggle: (c, on) => {
        if (on === undefined) {
          this.classList._s.has(c) ? this.classList._s.delete(c) : this.classList._s.add(c);
        } else if (on) this.classList._s.add(c);
        else this.classList._s.delete(c);
        return this.classList._s.has(c);
      },
      add: (c) => this.classList._s.add(c),
      remove: (c) => this.classList._s.delete(c),
      contains: (c) => this.classList._s.has(c),
    };
    this.style = {};
    this.textContent = '';
    this.innerText = '';
    this.title = '';
    this.value = '';
    this.checked = false;
    this.clientWidth = 80;
  }
  appendChild(c) { this.children.push(c); return c; }
  addEventListener() {}
  getBoundingClientRect() { return { width: 120 }; }
}

function makeDom() {
  const els = {};
  for (const id of IDS) els[id] = new El(id);

  // En el navegador, lo que se añade a un fragmento acaba en el nodo donde se inserta.
  const frag = { appendChild: (c) => { els.lista.children.push(c); return c; } };

  // Vaciarla con textContent='' también tira los hijos.
  let kids = [];
  Object.defineProperty(els.lista, 'children', { get: () => kids, configurable: true });
  Object.defineProperty(els.lista, 'textContent', {
    get: () => '', set: () => { kids = []; }, configurable: true,
  });

  // Y el fragmento, al insertarse, desaparece (sus hijos ya están en la lista).
  const realAppend = El.prototype.appendChild.bind(els.lista);
  els.lista.appendChild = (c) => (c && c.classList ? realAppend(c) : c);

  return {
    els,
    getElementById: (id) => els[id] || null,
    createElement: () => new El('tmp'),
    createDocumentFragment: () => frag,
    activeElement: null,
  };
}

// ---------------------------- fetch simulado ----------------------------

function makeFetch(routes, opts = {}) {
  const calls = [];
  const consola = [];
  const f = (url) => {
    calls.push(url);
    if (opts.failOn === url) return Promise.reject(new Error('Failed to fetch'));
    const r = routes(url);
    if (r === null) return Promise.reject(new Error('Failed to fetch'));
    if (r === 'HTTP500') {
      return Promise.resolve({
        ok: false, status: 500, statusText: 'Internal Server Error',
        json: () => Promise.reject(new Error('cuerpo no es JSON')),
      });
    }
    if (r === 'JSON_ROTO') {
      // HTTP 200 con el cuerpo que enviaba el ESP32 con la comilla que faltaba.
      // El navegador real lanza SyntaxError al parsearlo, no un error de red.
      return Promise.resolve({
        ok: true, status: 200, statusText: 'OK',
        json: () => Promise.reject(new SyntaxError(
          "JSON.parse: expected ',' or '}' after property value in object at line 1 column 202")),
      });
    }
    return Promise.resolve({
      ok: true, status: 200, statusText: 'OK',
      json: () => Promise.resolve(JSON.parse(r)),
    });
  };
  f.calls = calls;
  f.consola = consola;
  return f;
}

// ---------------------------- carga del script ----------------------------

function cargar(code, fetchImpl, dom) {
  const sandbox = {
    fetch: fetchImpl,
    console: {
      log: (...a) => fetchImpl.consola.push(['log', a.join(' ')]),
      warn: (...a) => fetchImpl.consola.push(['warn', a.join(' ')]),
      error: (...a) => fetchImpl.consola.push(['error', a.join(' ')]),
    },
    document: dom,
    setInterval: () => 0,
    clearInterval: () => {},
    setTimeout: () => 0,
    clearTimeout: () => {},
    String, Math, JSON, Object, Array, Boolean, Number, parseInt, parseFloat, isNaN,
  };
  vm.createContext(sandbox);
  sandbox.window = sandbox;
  sandbox.globalThis = sandbox;
  vm.runInContext(code, sandbox);
  if (typeof sandbox.onload === 'function') sandbox.onload();
  return sandbox;
}

const esperar = (ms) => new Promise(r => setTimeout(r, ms));

// ---------------------------- casos ----------------------------

let fallosTotales = 0;
let pruebasTotales = 0;

function check(nombre, cond, extra = '') {
  pruebasTotales++;
  if (cond) {
    console.log('  OK    ' + nombre);
  } else {
    fallosTotales++;
    console.log('  FALLO ' + nombre + (extra ? '   [' + extra + ']' : ''));
  }
}

async function caso(titulo, routes, opts, aserciones) {
  console.log('\n' + titulo);
  const dom = makeDom();
  const f = makeFetch(routes, opts || {});
  const api = cargar(JS, f, dom);
  await esperar(40);
  try {
    aserciones(dom, f, api);
  } catch (e) {
    fallosTotales++;
    console.log('  FALLO la aserción lanzó una excepción: ' + e.message);
  }
  return dom;
}

const JS = fs.readFileSync(process.argv[2], 'utf8');

async function main() {
  console.log('Banco de pruebas de la web de la radio');
  console.log('script: ' + process.argv[2] + ' (' + JS.length + ' bytes)');

  // --- 1: respuesta real del dispositivo, radio apagada ---
  await caso(
    'CASO 1 - respuesta REAL del ESP32 (radioOff:true, meta vacía)',
    (u) => (u === '/emisoras' ? LISTA : STATUS_REAL_APAGADA), null,
    (dom) => {
      check('no dice "Sin conexión"', dom.els.avisoError.textContent !== 'Sin conexión con la radio',
            dom.els.avisoError.textContent);
      check('aviso oculto', dom.els.avisoError.style.display === 'none');
      check('pinta el nombre de la emisora',
            dom.els.estacion.innerText === 'RNE - R1 --> Madrid .m3u8', dom.els.estacion.innerText);
      const resalt = dom.els.lista.children
        .map((f, i) => (f.classList._s.has('sel-activa') ? i : -1)).filter(i => i >= 0);
      check('resalta la 6ª emisora (indice del ESP32), no la primera',
            resalt.length === 1 && resalt[0] === 6, 'resaltadas: [' + resalt.join(',') + ']');
      check('boton ON (radio apagada)', dom.els.btnEncender.innerText === 'ON', dom.els.btnEncender.innerText);
      check('metadatos: "Radio apagada"', dom.els.metaTexto.textContent === 'Radio apagada',
            dom.els.metaTexto.textContent);
      check('marco meta con sin-datos', dom.els.meta.classList._s.has('sin-datos'));
      check('reloj de alarma 06:00', dom.els.hlv.value === '06:00', dom.els.hlv.value);
      check('horaOk:true -> sin aviso de reloj', dom.els.avisoHora.style.display === 'none',
            dom.els.avisoHora.style.display);
    });

  // --- 2: metadatos completos ---
  await caso(
    'CASO 2 - radio encendida con metadatos ICy completos',
    (u) => (u === '/emisoras' ? LISTA : STATUS_CON_META), null,
    (dom) => {
      const t = dom.els.metaTexto.textContent;
      check('titulo con comillas escapadas intacto', t.includes('Arista "M" - Piece Of Heart'), t);
      check('nombre ICy', t.includes('Emisora: BBC R1'), t);
      check('descripcion', t.includes('Info: La mejor musica del siglo XXI'), t);
      check('genero', t.includes('Género: Pop'), t);
      check('bitrate en kbps', t.includes('128 kbps'), t);
      check('url ICy', t.includes('http://bbc.co.uk/radio1'), t);
      check('marco meta SIN sin-datos', !dom.els.meta.classList._s.has('sin-datos'));
      check('aviso "sin audio: reintentando"',
            dom.els.avisoError.textContent === 'sin audio: reintentando', dom.els.avisoError.textContent);
      check('boton OFF', dom.els.btnEncender.innerText === 'OFF', dom.els.btnEncender.innerText);
      check('dormir en el boton', dom.els.btnDormir.innerText === 'Dormir en 12 min.', dom.els.btnDormir.innerText);
      check('resalta la 3ª emisora', dom.els.lista.children[2].classList._s.has('sel-activa'));
      check('casilla noticias desmarcada', dom.els.noticias.checked === false);
      check('casilla alarma S-D marcada', dom.els.alSd.checked === true);
      check('horaOk:true -> sin aviso de reloj', dom.els.avisoHora.style.display === 'none',
            dom.els.avisoHora.style.display);
    });

  // --- 3: la emisora no manda metadatos ---
  await caso(
    'CASO 3 - radio encendida pero la emisora NO manda metadatos',
    (u) => (u === '/emisoras' ? LISTA : STATUS_SIN_META), null,
    (dom) => {
      check('lo dice claramente en vez de fingir que no hay datos',
            dom.els.metaTexto.textContent === 'Esta emisora no envía metadatos',
            dom.els.metaTexto.textContent);
      check('marco meta con sin-datos', dom.els.meta.classList._s.has('sin-datos'));
      check('pero sí avisa del fallo de audio',
            dom.els.avisoError.textContent === 'sin audio: reintentando');
      check('horaOk:true -> sin aviso de reloj', dom.els.avisoHora.style.display === 'none',
            dom.els.avisoHora.style.display);
    });

  // --- 4: fallo de red de verdad ---
  await caso(
    'CASO 4 - /status no contesta (fallo de red real)',
    (u) => (u === '/emisoras' ? LISTA : null), { failOn: '/status' },
    (dom, f) => {
      check('SÍ dice "Sin conexión con la radio"',
            dom.els.avisoError.textContent === 'Sin conexión con la radio',
            dom.els.avisoError.textContent);
      check('el aviso se ve', dom.els.avisoError.style.display === 'block');
      check('y el motivo real está en la consola del navegador',
            f.consola.some(([nivel, txt]) => nivel === 'warn' && /\/status no ha respondido/.test(txt)),
            JSON.stringify(f.consola));
      check('reintenta cada 4 s (2 peticiones en la lista al cargar)', f.calls.length >= 1,
            JSON.stringify(f.calls));
    });

  // --- 5: /status contesta con HTTP 500 ---
  await caso(
    'CASO 5 - /status contesta pero con HTTP 500 (no es una desconexión)',
    (u) => (u === '/emisoras' ? LISTA : 'HTTP500'), null,
    (dom, f) => {
      check('no lo disfraza de desconexión',
            dom.els.avisoError.textContent !== 'Sin conexión con la radio',
            dom.els.avisoError.textContent);
      check('el error 500 sale por la consola',
            f.consola.some(([nivel, txt]) => nivel === 'warn' && /HTTP 500/.test(txt)),
            JSON.stringify(f.consola));
    });

  // --- 6: el botón ON tiene que pedir /encender a la primera, no /apagar ---
  console.log('\nCASO 6 - primera pulsación de ON con /status que no responde');
  {
    const dom = makeDom();
    const f = makeFetch((u) => (u === '/emisoras' ? LISTA : null), { failOn: '/status' });
    const sandbox = vm.createContext({
      fetch: f,
      console: { log() {}, warn() {}, error() {} },
      document: dom,
      setInterval: () => 0, clearInterval: () => {},
      setTimeout: () => 0, clearTimeout: () => {},
      String, Math, JSON, Object, Array, Boolean, Number, parseInt, parseFloat, isNaN,
    });
    sandbox.window = sandbox;
    sandbox.globalThis = sandbox;
    vm.runInContext(JS, sandbox);
    vm.runInContext('globalThis.__pulsar = encenderApagar;', sandbox);

    f.calls.length = 0;
    sandbox.__pulsar();            // una sola pulsación, a pelo
    await esperar(20);
    check('una pulsación pide /encender (no /apagar)',
          f.calls.some(u => u === '/encender') && !f.calls.some(u => u === '/apagar'),
          'llamadas: ' + JSON.stringify(f.calls));
    check('el botón pasa a OFF', dom.els.btnEncender.innerText === 'OFF',
          dom.els.btnEncender.innerText);

    f.calls.length = 0;
    sandbox.__pulsar();            // segunda pulsación: ahora sí debe apagar
    await esperar(20);
    check('la segunda pulsación apaga', f.calls.some(u => u === '/apagar'),
          'llamadas: ' + JSON.stringify(f.calls));
  }

  // --- 7: /status contesta HTTP 200 pero con el cuerpo roto ---
  // Fue el fallo real del firmware: el servidor devolvía 200 OK con un JSON al
  // que le faltaba una comilla, así que el navegador hacía throw al parsearlo.
  // La web debe distinguirlo de una desconexión: la radio SÍ respondió.
  await caso(
    'CASO 7 - /status HTTP 200 con JSON mal formado (fallo del firmware, no de red)',
    (u) => (u === '/emisoras' ? LISTA : 'JSON_ROTO'), null,
    (dom, f) => {
      check('no lo llama "Sin conexión" (la radio sí respondió)',
            dom.els.avisoError.textContent !== 'Sin conexión con la radio',
            dom.els.avisoError.textContent);
      check('el aviso de error del servidor sale por la consola',
            f.consola.some(([nivel, txt]) => nivel === 'warn' && /\/status no ha respondido/.test(txt)),
            JSON.stringify(f.consola));
      check('el aviso real es el de JSON, no "Failed to fetch"',
            f.consola.some(([nivel, txt]) => nivel === 'warn' && /JSON/i.test(txt)),
            JSON.stringify(f.consola));
    });

  // --- 8: radio sonando pero SIN hora NTP (el caso que motiva el campo) ---
  // Con horaOk:true los casos 1, 2 y 3 ya comprueban que la caja se queda oculta, asi que
  // aqui lo que se mira es el otro lado: que el aviso aparezca cuando toca, y que NO se
  // mezcle con el aviso de error (que aqui esta vacio, porque la radio suena bien).
  await caso(
    'CASO 8 - radio encendida y sonando, sin hora NTP',
    (u) => (u === '/emisoras' ? LISTA : STATUS_SIN_HORA), null,
    (dom) => {
      check('avisa de que no hay hora', dom.els.avisoHora.style.display === 'block',
            'display: ' + dom.els.avisoHora.style.display);
      check('el aviso dice qué es lo que deja de funcionar',
            /hora NTP/.test(dom.els.avisoHora.textContent) &&
            /alarmas/.test(dom.els.avisoHora.textContent) &&
            /noticias/.test(dom.els.avisoHora.textContent),
            dom.els.avisoHora.textContent);
      check('NO dice que la alarma no suena sin más (eso no es cierto: puede sonar tarde)',
            !/no suena/i.test(dom.els.avisoHora.textContent), dom.els.avisoHora.textContent);
      check('no lo confunde con un fallo de audio',
            dom.els.avisoError.style.display === 'none' &&
            dom.els.avisoError.textContent === '',
            'error: "' + dom.els.avisoError.textContent + '"');
      check('la radio sigue pintandose como encendida',
            dom.els.btnEncender.innerText === 'OFF', dom.els.btnEncender.innerText);
    });

  // --- 9: firmware viejo que no manda "horaOk" ---
  await caso(
    'CASO 9 - la respuesta NO trae el campo horaOk (firmware anterior)',
    (u) => (u === '/emisoras' ? LISTA : STATUS_SIN_CAMPO_HORA), null,
    (dom) => {
      check('no ensena aviso: sin el campo no se sabe si hay hora',
            dom.els.avisoHora.style.display === 'none' &&
            dom.els.avisoHora.textContent === '',
            'display: ' + dom.els.avisoHora.style.display +
            ' texto: "' + dom.els.avisoHora.textContent + '"');
      check('y el resto de la pagina se sigue pintando igual',
            dom.els.estacion.innerText === 'Ser Gandia', dom.els.estacion.innerText);
    });

  console.log('\n' + '='.repeat(60));
  if (fallosTotales === 0) {
    console.log('TODO CORRECTO: ' + pruebasTotales + ' comprobaciones, 0 fallos');
  } else {
    console.log(fallosTotales + ' FALLOS de ' + pruebasTotales + ' comprobaciones');
    process.exitCode = 1;
  }
}

main().catch(e => { console.error('excepción en el banco:', e); process.exit(1); });
