// ApexOS site: печатающийся вывод `fetch`, список команд с поиском и копирование кода.

(function () {
  'use strict';

  var reduce = window.matchMedia('(prefers-reduced-motion: reduce)').matches;

  var FETCH = [
    '',
    '   /\\_/\\   ',
    '  ( o.o )  ',
    '   > ^ <   ',
    '  ApexOS   ',
    '',
    '  apexos 2.0',
    '  ----------',
    '  OS:      ApexOS 2.0 x86_64',
    '  Kernel:  0.2.0 (Multiboot2, legacy VGA)',
    '  Host:    Ryzen 5 2400G / NVIDIA GTX 1050 Ti',
    '  Uptime:  7 min 12 sec',
    '  CPU:     AMD Ryzen 5 2400G with Radeon Vega Graphics',
    '  RAM:     256 MiB usable, 0 MiB kernel-FS',
    '  FS:      RAMFS (12 nodes, 4 KiB per file)',
    '  Shell:   apex',
    '  DE:      ApexDE (text GUI)',
    '  Network: up 10.0.2.15/24',
    '           10.0.2.15  gw 10.0.2.2',
    ''
  ];

  var tty = document.getElementById('tty');
  var input = document.getElementById('ttyInput');

  function render(lines) {
    return lines.map(function (line) {
      var esc = line.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
      if (/\/\\_\/\\|\( o\.o \)|> \^ </.test(line)) {
        return '<span class="art">' + esc + '</span>';
      }
      if (/^  [A-Z][a-z]+:\s/.test(line)) {
        var parts = line.split(/(:\s+)/);
        return '<span class="hl">' + parts[0] + '</span>' + esc.slice(parts[0].length);
      }
      return esc;
    }).join('\n');
  }

  function type() {
    if (!tty || !input) return;
    var banner = tty.querySelector('.tty__banner');
    var prompt = tty.querySelector('.tty__prompt');
    var caret = tty.querySelector('.caret');
    if (!banner || !prompt || !caret) return;

    var done = document.createElement('pre');
    done.className = 'tty__out';
    done.style.margin = '0';
    done.style.font = 'inherit';
    done.style.color = 'inherit';

    var source = render(FETCH);
    var i = 0;
    var step = Math.max(1, Math.ceil(source.length / 220));

    var first = true;
    function tick() {
      i = Math.min(source.length, i + step);
      done.innerHTML = source.slice(0, i);
      if (first) {
        prompt.parentNode.insertBefore(done, prompt);
        first = false;
      }
      if (i < source.length) {
        window.setTimeout(tick, 14);
      }
    }
    tick();
  }

  if (reduce) {
    if (tty) {
      var promptEl = tty.querySelector('.tty__prompt');
      var out = document.createElement('pre');
      out.className = 'tty__out';
      out.style.margin = '0';
      out.style.font = 'inherit';
      out.style.color = 'inherit';
      out.innerHTML = render(FETCH);
      if (promptEl) tty.insertBefore(out, promptEl.parentNode);
    }
  } else {
    window.setTimeout(type, 450);
  }

  // ---------- команды шелла: 63 команды, 72 имени с алиасами ----------

  var GROUPS = [
    ['files', 'Файлы'],
    ['text', 'Текст'],
    ['system', 'Система'],
    ['net', 'Сеть'],
    ['apps', 'Приложения']
  ];

  var COMMANDS = {
    files: [
      ['cd PATH', 'перейти в каталог, .. — на уровень выше'],
      ['pwd', 'текущий путь'],
      ['ls PATH', 'содержимое каталога (алиас dir)'],
      ['tree PATH', 'дерево каталогов целиком'],
      ['mkdir PATH', 'создать каталог с родителями'],
      ['touch PATH', 'создать пустой файл'],
      ['cat PATH', 'вывести файл'],
      ['write PATH TEXT', 'записать строку'],
      ['append PATH TEXT', 'дописать строку в конец'],
      ['cp / mv', 'копировать и переименовать'],
      ['rm / rmdir', 'удалить файл или каталог'],
      ['edit PATH', 'редактор, ^S сохранить, ^Q выйти'],
      ['stat PATH', 'тип и размер файла'],
      ['find [DIR] TEXT', 'поиск по всему дереву'],
      ['du [PATH]', 'сколько места занимает каталог'],
      ['df', 'свободные узлы и байты RAM-FS'],
      ['diff FILE1 FILE2', 'построчное сравнение']
    ],
    text: [
      ['grep [-i|-v] TEXT PATH', 'поиск строки, флаги регистра и инверсии'],
      ['head [-n N] PATH', 'первые N строк'],
      ['tail [-n N] PATH', 'последние N строк'],
      ['wc [-l|-w|-c] PATH', 'строки, слова, символы'],
      ['sort PATH', 'сортировка строк'],
      ['uniq PATH', 'убрать повторы строк'],
      ['rev PATH', 'развернуть каждую строку'],
      ['tac PATH', 'вывести строки задом наперёд'],
      ['nl PATH', 'нумерация строк'],
      ['hexdump PATH', 'hex + ASCII (алиас xxd)'],
      ['base64 [-d] PATH', 'кодирование и декодирование'],
      ['echo TEXT', 'вывод строки'],
      ['calc A OP B', 'арифметика в целых числах']
    ],
    system: [
      ['fetch', 'версия, CPU, память, сеть'],
      ['cpuinfo', 'бренд и листья CPUID'],
      ['meminfo', 'карта памяти из Multiboot2'],
      ['uptime', 'время с загрузки'],
      ['date', 'часы CMOS'],
      ['uname -a', 'версия ядра'],
      ['version', 'кратко о сборке'],
      ['whoami', 'текущий пользователь'],
      ['hostname [NAME]', 'имя машины — попадает в приглашение'],
      ['history [-c]', 'история команд и её очистка'],
      ['clear', 'очистить экран'],
      ['reboot / halt', 'перезагрузка и выключение']
    ],
    net: [
      ['ifconfig', 'состояние e1000 и адрес (алиас ip)'],
      ['ping HOST', 'ICMP-эхо'],
      ['netstat', 'таблицы ARP и сокетов'],
      ['host HOST', 'разрешение имени'],
      ['wget URL PATH', 'скачать файл в RAM-FS'],
      ['apm list', 'каталог пакетов с сервера'],
      ['apm search TEXT', 'фильтр по каталогу'],
      ['apm install PKG', 'скачать пакет в /pkgs']
    ],
    apps: [
      ['apexde', 'текстовая оболочка (алиасы de, gui)'],
      ['snake', 'змейка на таймере'],
      ['pong', 'пинг-понг на 100 Гц'],
      ['matrix', 'цифровой дождь, выход — любая клавиша'],
      ['banner TEXT', 'крупные буквы из блоков'],
      ['cowsay TEXT', 'корова повторяет текст'],
      ['rand [MAX]', 'случайное число'],
      ['sleep SEC', 'пауза'],
      ['run PATH', 'выполнить файл как команду'],
      ['exit', 'выйти из шелла']
    ]
  };

  var LABELS = {};
  GROUPS.forEach(function (g) { LABELS[g[0]] = g[1]; });

  var list = document.getElementById('cmdList');
  var chips = Array.prototype.slice.call(document.querySelectorAll('.chip'));
  var search = document.getElementById('cmdSearch');
  var activeGroup = 'files';

  function paint(group) {
    if (!list) return;
    var items = COMMANDS[group] || [];
    list.innerHTML = items.map(function (pair) {
      return '<div class="cmd"><code>' + pair[0] + '</code><span>' + pair[1] + '</span></div>';
    }).join('');
    list.setAttribute('data-group', group);
  }

  function paintSearch(query) {
    if (!list) return;
    var q = query.toLowerCase();
    var hits = [];
    GROUPS.forEach(function (g) {
      (COMMANDS[g[0]] || []).forEach(function (pair) {
        if ((pair[0] + ' ' + pair[1]).toLowerCase().indexOf(q) !== -1) {
          hits.push({ group: g[0], cmd: pair[0], desc: pair[1] });
        }
      });
    });
    if (!hits.length) {
      list.innerHTML = '<div class="cmd cmd--empty"><span>Ничего не найдено по «' +
        query.replace(/</g, '&lt;') + '»</span></div>';
      return;
    }
    list.innerHTML = hits.map(function (hit) {
      return '<div class="cmd"><code>' + hit.cmd + '</code><span>' + hit.desc +
        '</span><em class="cmd__group">' + LABELS[hit.group] + '</em></div>';
    }).join('');
    list.setAttribute('data-group', 'search');
  }

  chips.forEach(function (chip) {
    chip.addEventListener('click', function () {
      chips.forEach(function (c) { c.setAttribute('aria-selected', 'false'); });
      chip.setAttribute('aria-selected', 'true');
      activeGroup = chip.getAttribute('data-group');
      if (search) search.value = '';
      paint(activeGroup);
    });
    chip.addEventListener('keydown', function (ev) {
      if (ev.key !== 'ArrowRight' && ev.key !== 'ArrowLeft') return;
      var i = chips.indexOf(chip);
      var next = chips[(i + (ev.key === 'ArrowRight' ? 1 : chips.length - 1)) % chips.length];
      next.focus();
      next.click();
      ev.preventDefault();
    });
  });

  if (search) {
    search.addEventListener('input', function () {
      var q = search.value.trim();
      if (q) paintSearch(q);
      else paint(activeGroup);
    });
    search.addEventListener('keydown', function (ev) {
      if (ev.key === 'Escape') {
        search.value = '';
        paint(activeGroup);
      }
    });
  }

  paint(activeGroup);

  // ---------- копирование блоков кода ----------

  function addCopy(pre) {
    if (pre.querySelector('.copybtn')) return;
    var btn = document.createElement('button');
    btn.className = 'copybtn';
    btn.type = 'button';
    btn.textContent = 'копировать';
    btn.addEventListener('click', function () {
      var text = pre.innerText.replace(/\n+$/, '');
      var done = function () {
        btn.textContent = 'скопировано';
        window.setTimeout(function () { btn.textContent = 'копировать'; }, 1500);
      };
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(done, function () {});
      } else {
        var ta = document.createElement('textarea');
        ta.value = text;
        document.body.appendChild(ta);
        ta.select();
        try { document.execCommand('copy'); done(); } catch (e) {}
        document.body.removeChild(ta);
      }
    });
    pre.appendChild(btn);
  }

  Array.prototype.forEach.call(
    document.querySelectorAll('.build pre, figure.codeblock pre'),
    addCopy
  );
})();