{
	// Architecture map: workers and pool
	const workers = document.getElementById('workers');
	const pool = document.getElementById('pool');
	if (workers && pool) {
		let w = '';
		for (let i = 0; i < 6; i++) {
			const y = 44 + i * 42;
			const isWait = i === 2;
			w += `<rect class="box" x="350" y="${y}" width="260" height="34" rx="6"/><text class="t" x="364" y="${y + 22}">Worker ${i}</text><text class="s" x="452" y="${y + 22}">core ${i}${i === 0 ? ' + main' : ''}${isWait ? ', job waits' : ''}</text>` +
				`<circle cx="586" cy="${y + 17}" r="9" ${isWait ? 'class="rf"' : 'fill="currentColor"'}/>`;
		}
		workers.innerHTML = w;
		let p = '';
		for (let r = 0; r < 8; r++) for (let c = 0; c < 16; c++) {
			const idx = r * 16 + c;
			const used = idx < 6, waiting = idx >= 6 && idx < 11;
			p += `<circle cx="${714 + c * 14}" cy="${56 + r * 14}" r="4.6" ${waiting ? 'class="rf"' : used ? 'fill="none" stroke="currentColor"' : 'class="sea2" stroke="currentColor" stroke-width=".6"'}/>`;
		}
		p += `<text class="s" x="712" y="182">128 × 128 KiB stacks</text>`;
		p += `<text class="s" x="712" y="204">one stack size</text>`;
		pool.innerHTML = p;
	}

	// Wait and resume steps
	const steps = [
		{ queue: 1, worker: 'A', counter: '1', wait: [], ready: [], pool: ['B', 'C'], hl: 'worker' },
		{ queue: 1, worker: 'B', counter: '1', wait: ['A'], ready: [], pool: ['C'], hl: 'wait' },
		{ queue: 0, worker: 'B', counter: '1', wait: ['A'], ready: [], pool: ['C'], hl: 'worker' },
		{ queue: 0, worker: 'B', counter: '0', wait: [], ready: ['A'], pool: ['C'], hl: 'ready' },
		{ queue: 0, worker: 'A', counter: '0', wait: [], ready: [], pool: ['C', 'B'], hl: 'pool' },
		{ queue: 0, worker: 'A', counter: '0', wait: [], ready: [], pool: ['C', 'B'], hl: 'worker' }
	];
	const stroke = (on) => on ? 'stroke="var(--route)" stroke-width="3"' : 'stroke="currentColor" stroke-width="1.2"';
	const fiber = (x, y, r, letter, isRoute) =>
		`<circle cx="${x}" cy="${y}" r="${r}" ${isRoute ? 'fill="var(--route)"' : 'fill="var(--sea2)" stroke="currentColor" stroke-width="1"'}/>` +
		`<text x="${x}" y="${y + 5}" text-anchor="middle" font-size="14" font-weight="800" ${isRoute ? 'style="fill:#fff"' : ''}>${letter}</text>`;
	document.querySelectorAll('#steps .step svg').forEach((svg, i) => {
		const s = steps[i];
		if (!s) return;
		let h = '';
		h += `<text class="s" x="6" y="13">Jobs</text><rect x="6" y="20" width="44" height="112" rx="6" fill="var(--panel)" ${stroke(false)}/>`;
		for (let k = 0; k < s.queue; k++) h += `<rect class="tok" x="13" y="${110 - k * 20}" width="30" height="14" rx="3"/>`;
		h += `<text class="s" x="58" y="13">Worker</text><rect x="58" y="20" width="74" height="52" rx="6" fill="var(--panel)" ${stroke(s.hl === 'worker')}/>`;
		h += fiber(95, 46, 15, s.worker, s.worker === 'A' && i >= 4);
		h += `<text class="s" x="140" y="13">Counter c</text><rect x="140" y="20" width="154" height="52" rx="6" fill="var(--panel)" ${stroke(s.hl === 'wait')}/>`;
		h += `<text x="150" y="56" font-size="26" font-weight="800">${s.counter}</text><text class="s" x="180" y="38">wait list</text>`;
		s.wait.forEach((f, k) => { h += fiber(200 + k * 24, 54, 11, f, true); });
		h += `<rect x="58" y="80" width="114" height="52" rx="6" fill="var(--panel)" ${stroke(s.hl === 'ready')}/><text class="s" x="64" y="96">Ready</text>`;
		s.ready.forEach((f, k) => { h += fiber(82 + k * 24, 116, 11, f, true); });
		h += `<rect x="180" y="80" width="114" height="52" rx="6" fill="var(--panel)" ${stroke(s.hl === 'pool')}/><text class="s" x="186" y="96">Pool</text>`;
		s.pool.forEach((f, k) => { h += fiber(202 + k * 26, 116, 10, f, false); });
		svg.innerHTML = h;
	});

	// Copy buttons
	document.querySelectorAll('.code button').forEach((button) => {
		button.addEventListener('click', () => {
			const pre = button.closest('.code').querySelector('pre');
			const text = pre ? pre.textContent : '';
			const done = (label) => { button.textContent = label; setTimeout(() => { button.textContent = 'Copy'; }, 1600); };
			if (navigator.clipboard && navigator.clipboard.writeText) {
				navigator.clipboard.writeText(text).then(() => done('Copied'), () => done('Not copied'));
			} else {
				done('Not copied');
			}
		});
	});
}
