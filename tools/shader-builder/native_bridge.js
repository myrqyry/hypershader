// Headless boundary shared by the native Qt editor and the existing compiler.
(() => {
    const catalog = new window.NodeCatalog(window.NODE_CATALOG);
    const numeric = new Set(['float','float2','float3','float4','int']);
    const fail = message => { throw new Error(message); };
    const finite = value => typeof value === 'number' && Number.isFinite(value) && Math.abs(value) <= 1e9;
    function validValue(value, type) {
        if (type === 'bool') return typeof value === 'boolean';
        if (type === 'int') return finite(value) && Number.isInteger(value);
        if (type === 'float') return finite(value);
        if (/^float[234]$/.test(type)) {
            if (finite(value)) return true;
            return value !== null && typeof value === 'object' && !Array.isArray(value) &&
                Object.keys(value).every(k => /^[xyzwrgba]$/.test(k) && finite(value[k]));
        }
        return false;
    }
    function validate(raw) {
        const data = JSON.parse(raw);
        if (!data || data.version !== 1) fail('Unsupported graph version');
        if (data.name !== undefined && (typeof data.name !== 'string' || data.name.length > 512)) fail('Invalid graph name');
        if (!Array.isArray(data.nodes) || !Array.isArray(data.edges) || data.nodes.length > 512 || data.edges.length > 4096)
            fail('Invalid or excessive graph size');
        const byId = new Map(), occupied = new Set(), outgoing = new Map();
        for (const n of data.nodes) {
            if (!n || typeof n.id !== 'string' || !/^node_[1-9][0-9]{0,8}$/.test(n.id)) fail('Invalid node id');
            if (byId.has(n.id)) fail('Duplicate node id');
            const def = catalog.findNode(n.type);
            if (!def) fail('Unknown node type: ' + n.type);
            if (!n.position || !finite(n.position.x) || !finite(n.position.y)) fail('Invalid node position');
            const values = n.values || {};
            if (typeof values !== 'object' || Array.isArray(values)) fail('Invalid values');
            for (const k of Object.keys(values)) {
                const input = (def.inputs || []).find(p => p.name === k);
                if (!input || !validValue(values[k], input.type)) fail('Invalid value: ' + n.id + '.' + k);
            }
            byId.set(n.id, def);
            outgoing.set(n.id, []);
        }
        if (data.nodes.filter(n=>n.type==='output_color').length > 1) fail('Only one Final Output is supported');
        for (const edge of data.edges) {
            if (!edge || !edge.from || !edge.to) fail('Invalid edge');
            const a = byId.get(edge.from.nodeId), b = byId.get(edge.to.nodeId);
            const out = a && (a.outputs || []).find(p => p.name === edge.from.port);
            const input = b && (b.inputs || []).find(p => p.name === edge.to.port);
            if (!out || !input) fail('Invalid connection port');
            if (out.type !== input.type && !(numeric.has(out.type) && numeric.has(input.type))) fail('Incompatible port types');
            const key = edge.to.nodeId + ':' + edge.to.port;
            if (occupied.has(key)) fail('Input already occupied');
            occupied.add(key);
            outgoing.get(edge.from.nodeId).push(edge.to.nodeId);
        }
        const active = new Set(), seen = new Set();
        function visit(id) {
            if (active.has(id)) fail('Cycle in shader graph');
            if (seen.has(id)) return;
            active.add(id);
            for (const next of outgoing.get(id)) visit(next);
            active.delete(id); seen.add(id);
        }
        for (const id of byId.keys()) visit(id);
        return data;
    }
    window.nativeGraph = {
        catalog: () => JSON.stringify(window.NODE_CATALOG),
        validate: raw => JSON.stringify(validate(raw)),
        compile: raw => {
            const graph = new window.ShaderGraph();
            graph.deserialize(validate(raw), catalog);
            return new window.ShaderCodeGenerator().generate(graph);
        }
    };
})();
