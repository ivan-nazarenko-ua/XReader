// Injected into the book page by ReaderWindow. The placeholder below is replaced
// with {block, offset} of the place to start from.
(() => {
    'use strict';

    let position = /*START*/ {block: 0, offset: 0};
    let restored = false;
    let timer = 0;

    const send = message => window.chrome.webview.postMessage(message);
    const blocks = () => document.querySelectorAll('p, h2');

    // Index of the first block that is at least partly below the window top.
    function firstVisible(list) {
        let low = 0;
        let high = list.length - 1;
        while (low < high) {
            const middle = (low + high) >> 1;
            if (list[middle].getBoundingClientRect().bottom > 0)
                high = middle;
            else
                low = middle + 1;
        }
        return low;
    }

    function readPosition() {
        const list = blocks();
        if (!list.length || window.scrollY <= 0)
            return {block: 0, offset: 0};
        const block = firstVisible(list);
        const rect = list[block].getBoundingClientRect();
        const offset = rect.height > 0 ? Math.min(Math.max(-rect.top / rect.height, 0), 1) : 0;
        return {block, offset};
    }

    function restorePosition() {
        const list = blocks();
        if (!list.length || (position.block === 0 && position.offset === 0))
            return;
        const rect = list[Math.min(position.block, list.length - 1)].getBoundingClientRect();
        window.scrollTo(window.scrollX, window.scrollY + rect.top + rect.height * position.offset);
    }

    const scrollRange = () => document.documentElement.scrollHeight - window.innerHeight;

    // True if the end of the text is visible. The page can be scrolled a little
    // further because of the margins, even if the whole book fits in the window.
    function atEnd() {
        const list = blocks();
        return !list.length || window.scrollY >= scrollRange() - 2
            || list[list.length - 1].getBoundingClientRect().bottom <= window.innerHeight;
    }

    function report() {
        timer = 0;
        const finished = atEnd();
        const progress = finished ? 1 : Math.max(window.scrollY / scrollRange(), 0);
        position = readPosition();
        send(`position ${position.block} ${position.offset.toFixed(4)} ${finished ? 1 : 0} ${progress.toFixed(4)}`);
    }

    document.addEventListener('DOMContentLoaded', () => {
        history.scrollRestoration = 'manual';
        restorePosition();
        // Skip the scroll event caused by the restoration itself.
        requestAnimationFrame(() => requestAnimationFrame(() => {
            restored = true;
            // A book that fits in the window may never be scrolled.
            if (atEnd())
                report();
        }));
    });

    let resizing = 0;
    window.addEventListener('scroll', () => {
        if (restored && !resizing && !timer)
            timer = setTimeout(report, 150);
    }, {passive: true});

    // Text reflows when the window is resized; stay at the same paragraph.
    window.addEventListener('resize', () => {
        if (!restored)
            return;
        clearTimeout(resizing);
        restorePosition();
        resizing = setTimeout(() => { resizing = 0; }, 200);
    });

    // A double click toggles full screen and should not select a word.
    document.addEventListener('mousedown', event => {
        if (event.detail > 1)
            event.preventDefault();
    });
    document.addEventListener('dblclick', () => send('toggle-fullscreen'));

    document.addEventListener('contextmenu', event => {
        event.preventDefault();
        send('context-menu');
    });

    document.addEventListener('keydown', event => {
        if (event.key === 'Escape') {
            send('leave-fullscreen');
        } else if (event.key === 'F11') {
            event.preventDefault();
            send('toggle-fullscreen');
        } else if (event.key === 'F5' || (event.ctrlKey && event.code === 'KeyR')) {
            event.preventDefault(); // a reload would lose the position
        }
    });

    // Links of the table of contents. Navigation is blocked, so scroll by hand.
    document.addEventListener('click', event => {
        const link = event.target.closest?.('a[href^="#"]');
        if (link)
            document.getElementById(link.getAttribute('href').slice(1))?.scrollIntoView();
    });

    for (const type of ['click', 'auxclick', 'dragstart', 'dragover', 'drop'])
        document.addEventListener(type, event => {
            if (type !== 'click' && type !== 'auxclick' || event.target.closest?.('a'))
                event.preventDefault();
        });
})();
