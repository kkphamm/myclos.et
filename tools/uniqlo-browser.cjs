const { chromium } = require('./playwright-core');

const storefront = 'https://www.uniqlo.com';
const pathPattern = /^\/us\/en\/products\/E\d{6}-\d{3}\/\d{2}\/?$/;
const allowedSizes = ['S', 'M', 'L'];
const flatten = text => text.replace(/\s+/g, ' ').trim();

function productLink(input) {
    const url = new URL(input);
    if (url.origin !== storefront || url.username || url.password || !pathPattern.test(url.pathname)) {
        throw new Error('Enter a UNIQLO US product link.');
    }
    return url;
}

function teeRows(chart) {
    const header = chart[0]?.map(cell => flatten(cell).toLowerCase()) ?? [];
    const columns = [
        /^size$/,
        /^(?:body )?length(?: \(back\)| back)$/,
        /^shoulder (?:width|span)(?: \(seam to seam\))?$/,
        /^(?:chest|body width|chest width)(?: \((?:flat|width)\))?$/,
        /^sleeve length \((?:center|centre) back\)$/,
    ].map(pattern => header.findIndex(cell => pattern.test(cell)));
    if (columns.some(index => index < 0)) return null;

    const rows = new Map();
    for (const cells of chart.slice(1)) {
        const size = flatten(cells[columns[0]] ?? '').replace(/^(?:MEN|WOMEN|UNISEX) /i, '');
        if (!allowedSizes.includes(size)) continue;
        const measurements = columns.slice(1).map(index => flatten(cells[index] ?? ''));
        if (rows.has(size) || measurements.some(cell => !/^\d+(?:\.\d+)?$/.test(cell))) return null;
        rows.set(size, [size, ...measurements].join(' '));
    }
    return allowedSizes.every(size => rows.has(size)) ? allowedSizes.map(size => rows.get(size)) : null;
}

const dyeColors = {
    white: 'f3f2ed', black: '29282a', gray: '8b8a8a', grey: '8b8a8a', beige: 'c7b697',
    brown: '755746', pink: 'd894a2', red: 'b13e3d', wine: '703d4f', orange: 'd17849',
    yellow: 'e0c874', green: '54725c', olive: '696b4c', blue: '5f809d', navy: '313d55',
    purple: '8d79a0', natural: 'ded2ba', cream: 'e8ddc5', gold: 'bba570', khaki: 'a99b76',
};

function estimateColor(name) {
    const words = name.toLowerCase().split(/\s+/);
    const base = words.findLast(word => word in dyeColors);
    if (!base) return 'e3e0dc';
    const amount = words.includes('dark') ? -.26 : words.includes('light') || words.includes('off') ? .33 : 0;
    return dyeColors[base].match(/../g).map(pair => {
        const value = Number.parseInt(pair, 16);
        return Math.round(value + (amount < 0 ? value : 255 - value) * amount).toString(16).padStart(2, '0');
    }).join('');
}

async function swatchColor(page, colorName) {
    try {
        const swatch = page.locator('main button[aria-pressed="true"] img').first();
        const source = new URL(await swatch.getAttribute('src', { timeout: 800 }), page.url());
        if (source.origin !== 'https://image.uniqlo.com' || !source.pathname.includes('_chip.')) return estimateColor(colorName);
        const response = await page.request.get(source.href, { timeout: 1800, maxRedirects: 0 });
        if (!response.ok()) return estimateColor(colorName);
        const bytes = await response.body();
        if (bytes.length > 150000) return estimateColor(colorName);
        const hex = await page.evaluate(async bytes => {
            const image = await createImageBitmap(new Blob([new Uint8Array(bytes)]));
            const canvas = document.createElement('canvas');
            canvas.width = canvas.height = 3;
            const context = canvas.getContext('2d');
            context.drawImage(image, image.width / 4, image.height / 4, image.width / 2, image.height / 2, 0, 0, 3, 3);
            image.close();
            const samples = context.getImageData(0, 0, 3, 3).data;
            return [0, 1, 2].map(channel =>
                Array.from({ length: 9 }, (_, sample) => samples[sample * 4 + channel])
                    .sort((a, b) => a - b)[4].toString(16).padStart(2, '0')).join('');
        }, Array.from(bytes));
        return hex;
    } catch {
        return estimateColor(colorName);
    }
}

async function openBrowser() {
    for (const channel of ['chrome', 'msedge']) {
        try {
            return await chromium.launch({ channel, headless: true, timeout: 6000 });
        } catch (error) {
            if (!error.message.includes('Executable doesn\'t exist')) throw error;
        }
    }
    throw new Error('Install Chrome or Microsoft Edge to retrieve UNIQLO product charts.');
}

async function listing(input) {
    const url = productLink(input);
    const browser = await openBrowser();
    try {
        const page = await browser.newPage({ locale: 'en-US' });
        page.setDefaultTimeout(5000);
        await page.route('**/*', route => {
            const kind = route.request().resourceType();
            return ['image', 'media', 'font'].includes(kind) ? route.abort() : route.continue();
        });
        const response = await page.goto(url.href, { waitUntil: 'domcontentloaded', timeout: 15000 });
        if (!response?.ok()) throw new Error('UNIQLO did not return the requested product.');

        const heading = page.locator('main h1').first();
        const name = flatten(await heading.innerText());
        productLink(page.url());
        const department = await page.title();
        const colorText = flatten(await page.getByText(/^Color:\s*\d{2}\s/i).first().innerText());
        const color = colorText.match(/^Color:\s*(\d{2})\s+(.+)$/i);
        if (!color) throw new Error('UNIQLO did not publish a color for this listing.');
        const requestedColor = url.searchParams.get('colorDisplayCode');
        if (requestedColor && requestedColor !== color[1]) throw new Error('UNIQLO changed the selected color. Choose an available color and try again.');

        const isTee = /\bt[ -]?shirt\b|\btee\b/i.test(name);
        const unsupported = /V[ -]neck|scoop[ -]neck|boat[ -]neck|mock[ -]neck|turtleneck|long[ -]sleeve|sleeveless|henley|hood|polo|\bset\b|kids|toddler|baby/i;
        if (!isTee || unsupported.test(`${name} ${department}`)) {
            throw new Error('Automatic modeling currently supports adult short-sleeve crew-neck tees.');
        }

        const fabricColor = swatchColor(page, color[2]);

        await page.getByRole('button', {name:'Size Guide', exact:true}).click();
        await page.getByRole('button', {name:'Product Size', exact:true}).click();
        const metric = page.getByRole('radio', {name:'CM', exact:true});
        if (!(await metric.isChecked())) await page.locator('label[for="drawer-unit-cm"]').click();
        await metric.waitFor({ state: 'attached' });
        if (!(await metric.isChecked())) throw new Error('The UNIQLO chart did not switch to centimeters.');
        const table = page.getByRole('table').filter({has:page.getByRole('columnheader',{name:/length.*back/i})}).first();
        await table.waitFor({ state:'visible' });
        const chart = await table.locator('tr').evaluateAll(rows => rows.map(row => Array.from(row.cells, cell => cell.innerText)));
        const rows = teeRows(chart);
        if (!rows) throw new Error('This product has no complete finished-garment tee chart for S, M, and L.');

        const women = /women(?:['’]s)?\b/i.test(department) && !/unisex/i.test(department);
        const oversized = /oversiz|boxy|drop(?:ped)?[ -]shoulder/i.test(name);
        return ['OK', name, color[2], color[1], await fabricColor, women ? '0' : '1', oversized ? '1' : '0', ...rows];
    } finally {
        await browser.close();
    }
}

function print(lines) {
    process.stdout.write(`${lines.join('\n')}\n`);
}

const deadline = setTimeout(() => {
    print(['ERROR', 'UNIQLO took too long to return the finished size chart.']);
    process.exitCode = 1;
    process.stdout.end(() => process.exit(1));
}, 35000);

listing(process.argv[2]).then(print, error => {
    if (process.env.MYCLOSET_IMPORT_DEBUG === '1') console.error(error.message);
    const known = error.constructor === Error && !error.message.includes('\n');
    print(['ERROR', known ? error.message : 'Could not read the finished size chart from UNIQLO.']);
    process.exitCode = 1;
}).finally(() => clearTimeout(deadline));
