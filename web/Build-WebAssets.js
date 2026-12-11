const fs = require('fs');
const path = require('path');
const { minify } = require('html-minifier-terser');
const zopfli = require('@gfx/zopfli');

const SAVE_PATH = '../src/Helper/GeneratedWebAssets.h';

const minifyOptions = {
    collapseWhitespace: true,
    removeComments: true,
    removeRedundantAttributes: true,
    removeScriptTypeAttributes: true,
    removeStyleLinkTypeAttributes: true,
    useShortDoctype: true,
    minifyCSS: true,
    minifyJS: true
};

async function processFile(filePath) {
    const content = fs.readFileSync(filePath, 'utf8');
    const minified = await minify(content, minifyOptions);
    return new Promise((resolve, reject) => {
        zopfli.gzip(Buffer.from(minified), {}, (err, compressed) => {
            if (err) reject(err);
            else resolve(compressed);
        });
    });
}

function addLineBreaks(buffer) {
    let result = '';
    for (let i = 0; i < buffer.length; i++) {
        result += '0x' + buffer[i].toString(16).padStart(2, '0') + ', ';
        if ((i + 1) % 16 === 0) result += '\n  ';
    }
    return result;
}

async function run() {
    console.log('Building Web Assets...');
    
    try {
        const gzippedHome = await processFile(path.resolve(__dirname, 'HomePage.html'));
        const gzippedOta = await processFile(path.resolve(__dirname, 'OTAPage.html'));

        const fileContent = `// Auto-generated file. DO NOT EDIT.
#pragma once
#include <pgmspace.h>

const uint32_t HOME_PAGE_HTML_GZ_SIZE = ${gzippedHome.length};
const uint8_t HOME_PAGE_HTML_GZ[] PROGMEM = { 
  ${addLineBreaks(gzippedHome)}
};

const uint32_t OTA_PAGE_HTML_GZ_SIZE = ${gzippedOta.length};
const uint8_t OTA_PAGE_HTML_GZ[] PROGMEM = { 
  ${addLineBreaks(gzippedOta)}
};
`;

        fs.writeFileSync(path.resolve(__dirname, SAVE_PATH), fileContent);
        console.log('Successfully generated ' + SAVE_PATH);
        console.log('Home Page GZ size: ' + gzippedHome.length + ' bytes');
        console.log('OTA Page GZ size: ' + gzippedOta.length + ' bytes');
    } catch (err) {
        console.error('Error building web assets:', err);
        process.exit(1);
    }
}

run();
