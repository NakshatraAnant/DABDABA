// Runs the mockups in design/mockups: {{value}} text, <sc-for> lists, onClick handlers and setState.
// The mockups ask for this file by name, but it was not in the design pack.
window.DCLogic = class {
  setState(next) {
    this.state = { ...(this.state || {}), ...next };
    this.draw();
  }
};
document.addEventListener('DOMContentLoaded', () => {
  const host = document.querySelector('x-dc');
  const script = document.querySelector('[data-dc-script]');
  const helmet = host.querySelector('helmet');
  if (helmet) document.head.append(...helmet.childNodes);
  helmet?.remove();
  const template = host.cloneNode(true);
  const Component = script ? new Function('DCLogic', `${script.textContent}\nreturn Component;`)(window.DCLogic) : class extends window.DCLogic { renderVals() { return {}; } };
  const component = new Component();

  const read = (path, scope) => path.trim().split('.').reduce((v, key) => (v == null ? v : v[key]), scope);
  const fill = (text, scope) => text.replace(/\{\{([^}]+)\}\}/g, (_, path) => read(path, scope) ?? '');
  function build(node, scope) {
    if (node.nodeType === Node.TEXT_NODE) return [document.createTextNode(fill(node.data, scope))];
    if (node.nodeType !== Node.ELEMENT_NODE) return [];
    const children = (s) => [...node.childNodes].flatMap((child) => build(child, s));
    if (node.localName === 'sc-for') {
      const list = read(node.getAttribute('list').replace(/[{}]/g, ''), scope) || [];
      return list.flatMap((item) => children({ ...scope, [node.getAttribute('as')]: item }));
    }
    const copy = node.cloneNode(false);
    for (const { name, value } of [...node.attributes]) {
      if (/^on/.test(name) && value.includes('{{')) {
        copy.removeAttribute(name);
        const handler = read(value.replace(/[{}]/g, ''), scope);
        if (typeof handler === 'function') copy.addEventListener(name.slice(2), handler);
      } else if (value.includes('{{')) copy.setAttribute(name, fill(value, scope));
    }
    copy.append(...children(scope));
    return [copy];
  }
  component.draw = () => {
    const scope = component.renderVals ? component.renderVals() : {};
    host.replaceChildren(...[...template.childNodes].flatMap((node) => build(node, scope)));
  };
  component.draw();
});
