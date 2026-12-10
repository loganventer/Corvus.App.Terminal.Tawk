import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseOpenGraph, siteName, tileColour, tileInitial } from '../src/link-preview.js';

test('page images come best first, then icons', () => {
    const page = `<title>Fallback</title><link rel="icon" href="/favicon.png"><link rel="apple-touch-icon" href="/touch.png">
<meta name="twitter:image" content="https://cdn.example/tw.jpg"><meta property="og:image" content="https://cdn.example/og.jpg">
<meta property="og:title" content="Song &amp; Title">`;
    const og = parseOpenGraph(page);
    assert.equal(og.title, 'Song & Title');
    assert.deepEqual(og.images, ['https://cdn.example/og.jpg', 'https://cdn.example/tw.jpg', '/touch.png', '/favicon.png']);
});

test('the title falls back to the title tag', () => {
    const og = parseOpenGraph('<title> Plain   page </title>');
    assert.equal(og.title, 'Plain page');
    assert.deepEqual(og.images, []);
});

test('the site name drops www', () => {
    assert.equal(siteName(new URL('https://WWW.Example.com/path')), 'example.com');
});

test('the tile initial skips punctuation', () => {
    assert.equal(tileInitial('-music.example'), 'M');
    assert.equal(tileInitial(''), '#');
});

test('a site keeps its tile colour, the same one the Go bridge picks', () => {
    assert.equal(tileColour('example.com'), '#34495E');
    assert.equal(tileColour('youtube.com'), '#16A085');
});
