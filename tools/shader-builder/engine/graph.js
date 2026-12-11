/**
 * hypershader Visual Builder - Graph Engine
 * Core data model for node graph with serialization
 */

class ShaderGraph {
    constructor() {
        this.nodes = new Map();
        this.edges = [];
        this.nextNodeId = 1;
        this.nextEdgeId = 1;
        this.selectedNodes = new Set();
        this.listeners = new Map();
    }

    // Event system
    on(event, callback) {
        if (!this.listeners.has(event)) {
            this.listeners.set(event, []);
        }
        this.listeners.get(event).push(callback);
    }

    emit(event, data) {
        const callbacks = this.listeners.get(event) || [];
        callbacks.forEach(cb => cb(data));
    }

    // Node management
    addNode(type, position, catalog) {
        if (this.nodes.size >= 512 || (type === "output_color" && this.getOutputNode())) return null;
        const nodeDef = catalog.findNode(type);
        if (!nodeDef) {
            console.error(`Unknown node type: ${type}`);
            return null;
        }

        const id = `node_${this.nextNodeId++}`;
        const node = {
            id,
            type,
            position: { ...position },
            definition: nodeDef,
            values: {},
            collapsed: false
        };

        // Initialize default values
        if (nodeDef.inputs) {
            nodeDef.inputs.forEach(input => {
                if (input.default !== undefined) {
                    node.values[input.name] = input.default;
                }
            });
        }

        this.nodes.set(id, node);
        this.emit('nodeAdded', node);
        this.emit('changed');
        return node;
    }

    removeNode(nodeId) {
        const node = this.nodes.get(nodeId);
        if (!node) return;

        const removed = this.edges.filter(edge => edge.from.nodeId === nodeId || edge.to.nodeId === nodeId);
        this.edges = this.edges.filter(edge => !removed.includes(edge));
        this.nodes.delete(nodeId);
        this.selectedNodes.delete(nodeId);
        for (const edge of removed) this.emit('edgeRemoved', edge);
        this.emit('nodeRemoved', node);
        this.emit('changed');
    }

    getNode(nodeId) {
        return this.nodes.get(nodeId);
    }

    moveNode(nodeId, position) {
        const node = this.nodes.get(nodeId);
        if (node) {
            if (node.position.x === position.x && node.position.y === position.y) return;
            node.position = { ...position };
            this.emit('nodeMoved', node);
            this.emit('changed');
        }
    }

    setNodeValue(nodeId, portName, value) {
        const node = this.nodes.get(nodeId);
        if (node) {
            if (JSON.stringify(node.values[portName]) === JSON.stringify(value)) return;
            node.values[portName] = value;
            this.emit('nodeValueChanged', { node, portName, value });
            this.emit('changed');
        }
    }

    // Selection
    selectNode(nodeId, additive = false) {
        if (!additive) {
            this.selectedNodes.clear();
        }
        this.selectedNodes.add(nodeId);
        this.emit('selectionChanged', this.selectedNodes);
    }

    deselectAll() {
        this.selectedNodes.clear();
        this.emit('selectionChanged', this.selectedNodes);
    }

    // Edge management
    canConnect(fromNodeId, fromPort, toNodeId, toPort) {
        const fromNode = this.nodes.get(fromNodeId);
        const toNode = this.nodes.get(toNodeId);

        if (!fromNode || !toNode) return false;
        if (fromNodeId === toNodeId) return false;

        // Find port definitions
        const fromPortDef = fromNode.definition.outputs?.find(p => p.name === fromPort);
        const toPortDef = toNode.definition.inputs?.find(p => p.name === toPort);

        if (!fromPortDef || !toPortDef) return false;

        if (!this.typesCompatible(fromPortDef.type, toPortDef.type)) return false;
        // Adding an edge must not create a dependency cycle.
        const pending = [toNodeId], seen = new Set();
        while (pending.length) {
            const id = pending.pop();
            if (id === fromNodeId) return false;
            if (seen.has(id)) continue;
            seen.add(id);
            for (const edge of this.edges) if (edge.from.nodeId === id) pending.push(edge.to.nodeId);
        }
        return true;
    }

    typesCompatible(fromType, toType) {
        if (fromType === toType) return true;
        
        // Allow implicit conversions
        const numericTypes = ['float', 'float2', 'float3', 'float4', 'int'];
        if (numericTypes.includes(fromType) && numericTypes.includes(toType)) {
            return true;
        }
        
        return false;
    }

    connect(fromNodeId, fromPort, toNodeId, toPort) {
        if (!this.canConnect(fromNodeId, fromPort, toNodeId, toPort)) {
            return false;
        }

        const existing = this.getInputConnection(toNodeId,toPort);
        if (existing?.from.nodeId === fromNodeId && existing.from.port === fromPort) return true;
        if (!existing && this.edges.length >= 4096) return false;
        if (existing) this.edges = this.edges.filter(edge => edge !== existing);
        const edge = {
            id: `edge_${this.nextEdgeId++}`,
            from: { nodeId: fromNodeId, port: fromPort },
            to: { nodeId: toNodeId, port: toPort }
        };

        this.edges.push(edge);
        if (existing) this.emit('edgeRemoved', existing);
        this.emit('edgeAdded', edge);
        this.emit('changed');
        return true;
    }

    disconnect(edgeId) {
        const index = this.edges.findIndex(e => e.id === edgeId);
        if (index !== -1) {
            const edge = this.edges.splice(index, 1)[0];
            this.emit('edgeRemoved', edge);
            this.emit('changed');
        }
    }

    getInputConnection(nodeId, portName) {
        return this.edges.find(e => e.to.nodeId === nodeId && e.to.port === portName);
    }

    getOutputConnections(nodeId, portName) {
        return this.edges.filter(e => e.from.nodeId === nodeId && e.from.port === portName);
    }

    // Topological sort for code generation
    topologicalSort() {
        const visited = new Set();
        const sorted = [];
        const visiting = new Set();

        const visit = (nodeId) => {
            if (visited.has(nodeId)) return true;
            if (visiting.has(nodeId)) return false; // Cycle detected

            visiting.add(nodeId);

            // Visit dependencies (nodes connected to inputs)
            const node = this.nodes.get(nodeId);
            if (node && node.definition.inputs) {
                for (const input of node.definition.inputs) {
                    const edge = this.getInputConnection(nodeId, input.name);
                    if (edge) {
                        if (!visit(edge.from.nodeId)) {
                            console.error('Cycle detected in graph');
                            return false;
                        }
                    }
                }
            }

            visiting.delete(nodeId);
            visited.add(nodeId);
            sorted.push(nodeId);
            return true;
        };

        // Find output nodes and start from there
        for (const [nodeId, node] of this.nodes) {
            if (node.definition.category === 'Output') {
                visit(nodeId);
            }
        }

        // Visit any unconnected nodes
        for (const nodeId of this.nodes.keys()) {
            if (!visited.has(nodeId)) {
                visit(nodeId);
            }
        }

        return sorted;
    }

    // Find output node
    getOutputNode() {
        for (const [nodeId, node] of this.nodes) {
            if (node.type === 'output_color') {
                return node;
            }
        }
        return null;
    }

    // Serialization
    serialize() {
        return {
            version: 1,
            nodes: Array.from(this.nodes.values()).map(node => ({
                id: node.id,
                type: node.type,
                position: node.position,
                values: node.values
            })),
            edges: this.edges.map(edge => ({
                from: edge.from,
                to: edge.to
            }))
        };
    }

    deserialize(data, catalog) {
        this.clear(false);

        if (data.version !== 1) {
            console.warn('Unknown graph version:', data.version);
        }

        // Restore nodes
        let maxId = 0;
        for (const nodeData of data.nodes) {
            const nodeDef = catalog.findNode(nodeData.type);
            if (!nodeDef) {
                console.warn(`Unknown node type during load: ${nodeData.type}`);
                continue;
            }

            const node = {
                id: nodeData.id,
                type: nodeData.type,
                position: nodeData.position,
                definition: nodeDef,
                values: nodeData.values || {},
                collapsed: false
            };

            this.nodes.set(node.id, node);
            this.emit('nodeAdded', node);

            // Track max ID
            const idNum = parseInt(nodeData.id.replace('node_', ''));
            if (!isNaN(idNum) && idNum > maxId) {
                maxId = idNum;
            }
        }

        this.nextNodeId = maxId + 1;

        // Restore edges
        for (const edgeData of data.edges) {
            const edge = {
                id: `edge_${this.nextEdgeId++}`,
                from: edgeData.from,
                to: edgeData.to
            };
            this.edges.push(edge);
            this.emit('edgeAdded', edge);
        }
        this.emit('changed');
    }

    clear(notify = true) {
        const nodes = [...this.nodes.values()], edges = this.edges;
        this.nodes.clear();
        this.edges = [];
        this.selectedNodes.clear();
        this.nextNodeId = 1;
        this.nextEdgeId = 1;
        for (const edge of edges) this.emit('edgeRemoved', edge);
        for (const node of nodes) this.emit('nodeRemoved', node);
        this.emit('selectionChanged', this.selectedNodes);
        if (notify) this.emit('changed');
    }
}

// Export for use
window.ShaderGraph = ShaderGraph;
