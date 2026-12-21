// Reuse the very same graph fixture for browser pixels and native OBS compilation.
window.buildNumericFixture = function (catalog, integerOutput = false) {
    const graph = new ShaderGraph();
    const definitions = new Map();
    const builtins = {findNode: id => definitions.get(id) || catalog.findNode(id)};
    const add = (id, inputs, result, expression) => {
        definitions.set(id, {id, category: 'Math', inputs, outputs: [{name: 'result', type: result}], expression});
        return graph.addNode(id, {x: 0, y: 0}, builtins);
    };
    const wire = (a, b, input) => {
        if (!graph.connect(a.id, 'result', b.id, input)) throw new Error('Numeric fixture connection rejected');
    };
    const types = ['float', 'float2', 'float3', 'float4', 'int'];
    const values = {
        float: '0.25', float2: 'float2(0.25, 0.5)',
        float3: 'float3(0.25, 0.5, 0.75)', float4: 'float4(0.25, 0.5, 0.75, 0.2)', int: '1'
    };
    const expect = [
        ['0.25', 'float2(0.25, 0.25)', 'float3(0.25, 0.25, 0.25)', 'float4(0.25, 0.25, 0.25, 1.0)', '0'],
        ['0.25', values.float2, 'float3(0.25, 0.5, 0.0)', 'float4(0.25, 0.5, 0.0, 1.0)', '0'],
        ['0.25', values.float2, values.float3, 'float4(0.25, 0.5, 0.75, 1.0)', '0'],
        ['0.25', values.float2, values.float3, values.float4, '0'],
        ['1.0', 'float2(1.0, 1.0)', 'float3(1.0, 1.0, 1.0)', 'float4(1.0, 1.0, 1.0, 1.0)', '1']
    ];
    const output = graph.addNode('output_color', {x: 0, y: 0}, builtins);
    if (integerOutput) {
        wire(add('integer_output', [], 'int', '1'), output, 'color');
        return graph;
    }
    const checks = [];
    types.forEach((from, row) => {
        const source = add('from_' + from, [], from, values[from]);
        types.forEach((to, column) => {
            const node = add('edge_' + from + '_' + to, [{name: 'x', type: to}], to, '${x}');
            wire(source, node, 'x');
            const expected = expect[row][column];
            checks.push({
                node, name: 'n' + checks.length, type: to,
                compare: name => to === 'int' ? name + ' == ' + expected :
                    (to === 'float' ? 'abs(' + name + ' - ' + expected + ')' :
                        'distance(' + name + ', ' + expected + ')') + ' < 0.0001'
            });
        });
    });
    checks.push({
        node: add('rg_value', [{name: 'x', type: 'float2', default: {r: 0.25, g: 0.75}}], 'float2', '${x}'),
        name: 'rg', type: 'float2', compare: name => 'distance(' + name + ', float2(0.25, 0.75)) < 0.0001'
    });
    const predicate = checks.map(({name, compare}) => '(' + compare('${' + name + '}') + ')').join(' && ');
    const result = add('numeric_check', checks.map(({name,type}) => ({name,type})), 'float4',
        '(' + predicate + ') ? float4(0.25, 0.5, 0.75, 1.0) : float4(1.0, 0.0, 1.0, 1.0)');
    checks.forEach(({node,name}) => wire(node,result,name));
    wire(result,output,'color');
    return graph;
};
