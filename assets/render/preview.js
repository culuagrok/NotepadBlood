// The host sends plain text only. SVG images are isolated from the document.
(() => {
    if (typeof texToSVG !== 'function' || typeof pele?.render !== 'function') return false;
    const styles = document.createElement('style');
    styles.textContent = [
        'body{font:16px/1.5 "Segoe UI",sans-serif;padding:12px 20px;overflow-wrap:anywhere}',
        'h1,h2,h3,h4,h5,h6{margin:0.5em 0 0.2em;line-height:1.25}',
        'code,pre{font:0.9em Consolas,monospace;background:#80808024;white-space:pre-wrap}',
        'pre,blockquote{padding:0.6em;margin:0.4em 0}blockquote{border-left:3px solid #828da2}',
        'img{max-width:100%;vertical-align:middle}.display{display:block;margin:1em auto}',
        '.diagram{background:white;padding:6px;box-sizing:border-box;border-radius:5px}',
        'td,th{border:1px solid #9998;padding:3px 10px}table{border-collapse:collapse}',
        'div{white-space:pre-wrap;min-height:1.5em}ul,ol{margin:0;padding-left:1.6em}'
    ].join('');
    document.head.append(styles);
    function add(parent, name, text) {
        const node = document.createElement(name);
        if (text !== undefined) node.textContent = text;
        parent.append(node);
        return node;
    }
    let ink;
    function renderImage(parent, source, display, diagram = false) {
        try {
            if (source.length > (diagram ? 32768 : 8192)) throw Error('Expression too long');
            const svg = diagram ? pele.render(source).svg :
                texToSVG(source, display).replaceAll('currentColor', ink);
            if (!svg?.startsWith('<svg')) throw Error('Invalid diagram');
            const image = add(parent, 'img');
            image.className = diagram ? 'display diagram' : display ? 'display' : '';
            image.alt = source;
            image.onerror = () => image.replaceWith(document.createTextNode(source));
            image.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg);
        } catch {
            add(parent, display ? 'pre' : 'code', source);
        }
    }
    function inline(parent, line) {
        const tokens = /\x60([^\x60]+)\x60|\\\((.+?)\\\)|(?<!\\)\$(?!\s)([^$\n]*?\S)\$|\*\*(.+?)\*\*|~~(.+?)~~|\*([^*]+)\*|\[([^\]]+)\]\(([^)]+)\)/g;
        let pos = 0;
        for (const m of line.matchAll(tokens)) {
            parent.append(line.slice(pos, m.index));
            if (m[1]) add(parent, 'code', m[1]);
            else if (m[2] || m[3]) renderImage(parent, m[2] || m[3], false);
            else if (m[4]) add(parent, 'strong', m[4]);
            else if (m[5]) add(parent, 'del', m[5]);
            else if (m[6]) add(parent, 'em', m[6]);
            else add(parent, 'u', m[7]).title = m[8];
            pos = m.index + m[0].length;
        }
        parent.append(line.slice(pos));
    }
    function render(text) {
        const root = document.createDocumentFragment();
        const lines = text.split(/\r\n?|\n/);
        for (let i = 0; i < lines.length; ++i) {
            const line = lines[i];
            const fence = line.match(/^\s*(\x60{3,}|~{3,})\s*(\S*)/);
            const math = line.match(/^\s*(\$\$|\\\[)(.*)/);
            const heading = line.match(/^(#{1,6})\s+(.*)/);
            const list = line.match(/^\s*([-*+]|\d+\.)\s+(.*)/);
            if (fence) {
                const start = i + 1;
                while (++i < lines.length && !lines[i].trim().startsWith(fence[1])) {}
                const code = lines.slice(start, i).join('\n');
                if (fence[2].toLowerCase() === 'mermaid') renderImage(root, code, true, true);
                else add(root, 'pre', code);
            } else if (math) {
                const end = math[1] === '$$' ? '$$' : '\\]';
                let source = math[2];
                while (!source.trimEnd().endsWith(end) && i+1 < lines.length) source += '\n' + lines[++i];
                if (source.trimEnd().endsWith(end)) renderImage(root, source.trimEnd().slice(0,-2), true);
                else add(root, 'pre', math[1] + source);
            } else if (line.includes('|') && /^\s*\|?\s*:?-{3,}:?\s*\|/.test(lines[i+1])) {
                const table = add(root, 'table');
                const row = (str, type) => {
                    const tr = add(table,'tr');
                    for (const cell of str.trim().replace(/^\||\|$/g,'').split('|')) inline(add(tr,type),cell.trim());
                };
                row(line,'th');
                ++i;
                while (lines[i+1]?.includes('|')) row(lines[++i],'td');
            } else if (heading) inline(add(root,'h'+heading[1].length),heading[2]);
            else if (list) {
                const tag = list[1].endsWith('.') ? 'ol' : 'ul';
                const box = root.lastChild?.localName === tag ? root.lastChild : add(root,tag);
                inline(add(box,'li'),list[2].replace(/^\[ \]/,'☐').replace(/^\[x\]/i,'☑'));
            } else if (line.startsWith('>')) inline(add(root,'blockquote'),line.slice(1));
            else if (/^[-*_]{3,}$/.test(line)) add(root,'hr');
            else inline(add(root,'div'),line);
        }
        const scroll = window.scrollY;
        document.body.replaceChildren(root);
        window.scrollTo(0, scroll);
        document.title = 'Markdown preview (' + document.images.length + ' images)';
    }
    chrome.webview.addEventListener('message', ({data}) => {
        if (!data) { document.body.replaceChildren(); return; }
        const at = data.indexOf('\n');
        const [bg, fg, zoom] = data.slice(0,at).split(' ');
        ink = fg;
        Object.assign(document.body.style, {backgroundColor:bg, color:fg, zoom:zoom/100});
        render(data.slice(at+1));
    });
    return true;
})();
