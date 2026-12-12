// Offline check for the small Core graphs in the coding-agent guide.
// This is a starter subset. The server validates imports against the actual project.
import { readFileSync } from 'node:fs';

const schemas = new Map([
  ['string', (v) => typeof v === 'string'],
  ['boolean', (v) => typeof v === 'boolean'],
  ['double', Number.isFinite],
  ['integer', (v) => Number.isInteger(v) && v >= -2147483648 && v <= 2147483647],
]);

function check(ok, message) {
  if (!ok) throw new Error(message);
}

function fields(obj, path, allowed) {
  check(obj && typeof obj === 'object' && !Array.isArray(obj), `${path} must be an object`);
  check(Object.keys(obj).every((key) => allowed.includes(key)), `${path} allows only ${allowed.join(', ')}`);
}

function id(value, path) {
  check(typeof value === 'string' && /^[A-Za-z0-9][A-Za-z0-9_-]*$/.test(value), `${path} needs an ID like pump-1`);
}

function checkTwin(data) {
  fields(data, 'Root', ['digitalTwinsModels', 'digitalTwinsGraph']);
  const { digitalTwinsModels, digitalTwinsGraph } = data;
  check(Array.isArray(digitalTwinsModels) && digitalTwinsModels.length, 'Add a digitalTwinsModels array with at least one model');
  fields(digitalTwinsGraph, 'digitalTwinsGraph', ['digitalTwins', 'relationships']);
  const { digitalTwins, relationships } = digitalTwinsGraph;
  check(Array.isArray(digitalTwins) && digitalTwins.length >= 2, 'Add at least two twins to digitalTwins');
  check(Array.isArray(relationships) && relationships.length, 'Add a relationships array connecting the twins');

  const models = new Map();
  for (const [i, model] of digitalTwinsModels.entries()) {
    const path = `digitalTwinsModels[${i}]`;
    fields(model, path, ['@context', '@type', '@id', 'displayName', 'contents']);
    check(model['@context'] === 'dtmi:dtdl:context;3' && model['@type'] === 'Interface', `${path} must be a DTDL v3 Interface`);
    const dtmi = model['@id'];
    check(typeof dtmi === 'string' && /^dtmi:(?:[A-Za-z][A-Za-z0-9]*:)*[A-Za-z][A-Za-z0-9]*;[1-9][0-9]{0,8}$/.test(dtmi),
      `${path}.@id needs a DTMI like dtmi:example:Pump;1`);
    check(!models.has(dtmi), `${path}.@id duplicates another model`);
    check(!('displayName' in model) || typeof model.displayName === 'string', `${path}.displayName must be text`);
    check(Array.isArray(model.contents), `${path}.contents must be an array`);
    const properties = new Map();
    const links = new Map();
    for (const [j, item] of model.contents.entries()) {
      const field = `${path}.contents[${j}]`;
      const property = item?.['@type'] === 'Property';
      check(property || item?.['@type'] === 'Relationship', `${field} must be a Property or Relationship`);
      fields(item, field, ['@type', 'name', property ? 'schema' : 'target']);
      const name = item.name;
      check(typeof name === 'string' && /^[A-Za-z][A-Za-z0-9]*$/.test(name), `${field}.name must start with a letter and use only letters and digits`);
      check(!/password|secret|token|apikey|credential|privatekey/i.test(name), `${field} looks sensitive. Use only synthetic sample data`);
      check(!properties.has(name) && !links.has(name), `${field}.name duplicates another field`);
      if (property) {
        check(schemas.has(item.schema), `${field}.schema must be string, boolean, double or integer`);
        properties.set(name, item.schema);
      } else {
        links.set(name, item.target);
      }
    }
    models.set(dtmi, { properties, links, path });
  }
  for (const { links, path } of models.values()) {
    for (const [name, target] of links) check(models.has(target), `${path} relationship ${name} must target a declared model`);
  }

  const twins = new Map();
  for (const [i, twin] of digitalTwins.entries()) {
    const path = `digitalTwins[${i}]`;
    id(twin?.$dtId, `${path}.$dtId`);
    check(!twins.has(twin.$dtId), `${path}.$dtId duplicates another twin`);
    fields(twin.$metadata, `${path}.$metadata`, ['$model']);
    const model = models.get(twin.$metadata.$model);
    check(model, `${path}.$metadata.$model must reference a declared model`);
    fields(twin, path, ['$dtId', '$metadata', ...model.properties.keys()]);
    for (const [name, schema] of model.properties) {
      check(Object.hasOwn(twin, name) && schemas.get(schema)(twin[name]), `${path}.${name} must be a ${schema}`);
    }
    twins.set(twin.$dtId, { model, neighbors: new Set() });
  }

  const edges = new Set();
  const ids = new Set();
  for (const [i, rel] of relationships.entries()) {
    const path = `relationships[${i}]`;
    fields(rel, path, ['$sourceId', '$targetId', '$relationshipName', '$relationshipId']);
    const source = twins.get(rel.$sourceId);
    const target = twins.get(rel.$targetId);
    check(source && target && source !== target, `${path} must link two different existing twins`);
    const targetModel = source.model.links.get(rel.$relationshipName);
    check(targetModel && models.get(targetModel) === target.model, `${path} must match a relationship and target model declared by the source`);
    const edge = [rel.$sourceId, rel.$relationshipName, rel.$targetId].join(':');
    check(!edges.has(edge), `${path} duplicates another relationship`);
    edges.add(edge);
    if ('$relationshipId' in rel) {
      id(rel.$relationshipId, `${path}.$relationshipId`);
      check(!ids.has(rel.$relationshipId), `${path}.$relationshipId duplicates another ID`);
      ids.add(rel.$relationshipId);
    }
    source.neighbors.add(target);
    target.neighbors.add(source);
  }

  // Set iteration visits new entries, so this also walks indirect links.
  const reached = new Set([twins.get(digitalTwins[0].$dtId)]);
  for (const twin of reached) for (const neighbor of twin.neighbors) reached.add(neighbor);
  check(reached.size === twins.size, 'Connect every twin to the same graph');
  const counts = [`${models.size} model${models.size === 1 ? '' : 's'}`, `${twins.size} twins`, `${edges.size} relationship${edges.size === 1 ? '' : 's'}`];
  return `Local check passed: ${counts.join(', ')}. Nothing uploaded.`;
}

try {
  check(process.argv.length === 3, 'Usage: node check-twin.mjs twin.json');
  const data = JSON.parse(readFileSync(process.argv[2], 'utf8'));
  console.log(checkTwin(data));
} catch (error) {
  // Avoid printing JSON excerpts from malformed input.
  console.error(error instanceof SyntaxError ? 'Invalid JSON. Check quotes, commas and brackets.' : error.message);
  process.exitCode = 1;
}
