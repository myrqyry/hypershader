/**
 * hypershader Visual Builder - Main Application
 * Ties together UI, graph engine, and code generation
 */

class ShaderBuilderApp {
    constructor() {
        this.catalog = new NodeCatalog(NODE_CATALOG);
        this.graph = new ShaderGraph();
        this.codegen = new ShaderCodeGenerator();
        this.recoveryDraftId = null;
        this.recoverySaveTimer = null;
        this.undoStack = [];
        this.redoStack = [];
        this.historyDepth = 0;
        this.historyCurrent = null;
        this.historyGroup = null;
        
        // Canvas state
        this.canvas = {
            scale: 1,
            offsetX: 0,
            offsetY: 0,
            isDragging: false,
            dragStart: { x: 0, y: 0 },
            selectedNode: null
        };

        // Connection dragging state
        this.connecting = {
            active: false,
            fromNode: null,
            fromPort: null,
            isOutput: false,
            tempLine: null
        };

        // Init
        this.init();
    }

    init() {
        this.cacheElements();
        this.previewRenderer = null;
        this.previewError = null;
        try {
            this.previewRenderer = new ShaderPreviewRenderer(this.elements.previewCanvas);
        } catch (error) {
            this.previewError = error.message;
        }
        this.setupEventListeners();
        this.renderNodePalette();
        this.setupGraphListeners();
        this.resetHistory();
        
        // Initialize AI Pilot
        if (window.ShaderAIPilot) {
            this.aiPilot = new ShaderAIPilot(this);
            this.updateAIAvailability();
        }

        this.updateCode();

        const drawPreview = (timestamp) => {
            if (this.previewRenderer && this.previewRenderer.program) {
                try {
                    this.previewRenderer.renderFrame(timestamp);
                } catch (error) {
                    this.previewRenderer.clear();
                    this.showPreviewMessage(error.message);
                }
            }
            this.previewFrame = requestAnimationFrame(drawPreview);
        };
        this.previewFrame = requestAnimationFrame(drawPreview);
        window.addEventListener('pagehide', () => {
            cancelAnimationFrame(this.previewFrame);
            if (this.previewRenderer) this.previewRenderer.dispose();
        }, { once: true });
    }

    scheduleRecoverySave() {
        if (!window.shaderBridge) return;
        if (!this.recoveryDraftId) {
            this.recoveryDraftId = (crypto.randomUUID && crypto.randomUUID()) || `draft_${Date.now()}`;
        }

        if (this.recoverySaveTimer) {
            clearTimeout(this.recoverySaveTimer);
        }

        this.recoverySaveTimer = setTimeout(() => {
            const payload = JSON.stringify({
                name: this.elements.shaderName.value,
                ...this.graph.serialize()
            });
            window.shaderBridge.saveRecoveredDraft(this.recoveryDraftId, payload);
            this.recoverySaveTimer = null;
        }, 250);
    }

    clearRecoveryDraft() {
        if (!window.shaderBridge || !this.recoveryDraftId) return;
        if (this.recoverySaveTimer) {
            clearTimeout(this.recoverySaveTimer);
            this.recoverySaveTimer = null;
        }
        window.shaderBridge.deleteRecoveredDraft(this.recoveryDraftId);
        this.recoveryDraftId = null;
    }

    cacheElements() {
        this.elements = {
            canvasContainer: document.getElementById('canvasContainer'),
            nodesLayer: document.getElementById('nodesLayer'),
            connectionsLayer: document.getElementById('connectionsLayer'),
            nodeCategories: document.getElementById('nodeCategories'),
            nodeSearch: document.getElementById('nodeSearch'),
            propertiesContent: document.getElementById('propertiesContent'),
            codePreview: document.getElementById('codePreview'),
            previewCanvas: document.getElementById('previewCanvas'),
            previewOverlay: document.getElementById('previewOverlay'),
            contextMenu: document.getElementById('contextMenu'),
            toastContainer: document.getElementById('toastContainer'),
            zoomLevel: document.getElementById('zoomLevel'),
            shaderName: document.getElementById('shaderName'),
            aiInput: document.getElementById('aiPromptInput'),
            btnRunAI: document.getElementById('btnRunAI')
        };
    }

    setupEventListeners() {
        const bind = (id, action) => document.getElementById(id).addEventListener('click', action);
        bind('btnNew', () => this.newGraph());
        bind('btnUndo', () => this.restoreHistory(false));
        bind('btnRedo', () => this.restoreHistory(true));
        bind('btnLoad', () => this.loadGraph());
        bind('btnSave', () => this.saveGraph());
        bind('btnExport', () => this.exportShader());
        bind('btnCopyCode', () => this.copyCode());
        bind('btnZoomIn', () => this.zoom(1.15));
        bind('btnZoomOut', () => this.zoom(0.85));
        bind('btnFitView', () => this.fitView());
        document.getElementById('fileInput').addEventListener('change', e => this.handleFileLoad(e));
        this.elements.nodeSearch.addEventListener('input', () => this.filterNodes(this.elements.nodeSearch.value));
        document.getElementById('previewOnly').addEventListener('change', () => this.filterNodes(this.elements.nodeSearch.value));
        this.elements.canvasContainer.addEventListener('mousedown', e => this.onCanvasMouseDown(e));
        this.elements.canvasContainer.addEventListener('wheel', e => this.onCanvasWheel(e), { passive: false });
        document.addEventListener('mousemove', e => this.onCanvasMouseMove(e));
        document.addEventListener('mouseup', e => this.onCanvasMouseUp(e));
        document.addEventListener('keydown', e => this.onKeyDown(e));
        document.addEventListener('click', e => { if (!e.target.closest('.context-menu')) this.hideContextMenu(); });
        window.addEventListener('blur', () => this.cancelCanvasGesture());
        this.elements.shaderName.addEventListener('input', () => { this.recordHistory('name'); this.scheduleRecoverySave(); });

        const refreshPreview = document.getElementById('btnRefreshPreview');
        if (refreshPreview) refreshPreview.addEventListener('click', () => this.updatePreview());
        const curateButton = document.getElementById('btnCurate');
        if (curateButton) curateButton.addEventListener('click', () => this.curateGraph());

        // AI Pilot
        if (this.elements.btnRunAI) {
            this.elements.btnRunAI.addEventListener('click', () => this.runAIPilot());
            this.elements.aiInput.addEventListener('keydown', (e) => {
                if (e.key === 'Enter') this.runAIPilot();
            });
        }
    }

    curateGraph() {
        if (this.graph.nodes.size && !confirm('Replace this graph with a new curated composition? Save your current graph first if needed.')) return;
        try {
            const candidate = makeCuratedGraph(this.catalog);
            // Build a valid candidate before replacing any existing user work.
            this.codegen.generate(candidate.graph);
            this.codegen.buildPreviewShader(candidate.graph);
            this.replaceGraph(candidate.graph.serialize(), candidate.name);
            this.updateCode();
            this.fitView();
            this.showToast(candidate.name, 'success');
        } catch (error) {
            this.showToast('Curation failed: ' + error.message, 'error');
        }
    }

    updateAIAvailability() {
        const enabled = Boolean(this.aiPilot) && typeof window.hypershader_generateText === 'function';
        this.elements.aiInput.disabled = !enabled;
        this.elements.btnRunAI.disabled = !enabled || Boolean(this.aiPilot?.isGenerating);
        this.elements.aiInput.placeholder = enabled ? 'Ask AI to build or modify the shader…' : 'AI Pilot requires a connected local-model backend';
        document.querySelector('.ai-pilot-container').title = enabled ? '' : 'AI generation is unavailable in this session. Graph editing works normally.';
    }

    async runAIPilot() {
        const original = this.elements.aiInput.value;
        const prompt = original.trim();
        if (!prompt || !this.aiPilot || this.aiPilot.isGenerating ||
            typeof window.hypershader_generateText !== 'function') return;
        this.elements.btnRunAI.disabled = true;
        try {
            if (await this.aiPilot.processPrompt(prompt) && this.elements.aiInput.value === original)
                this.elements.aiInput.value = '';
        } finally { this.updateAIAvailability(); }
    }

    snapshot() {
        return JSON.stringify({ name: this.elements.shaderName.value, ...this.graph.serialize() });
    }

    resetHistory() {
        this.undoStack = [];
        this.redoStack = [];
        this.historyGroup = null;
        this.historyCurrent = this.snapshot();
        this.updateHistoryButtons();
    }

    updateHistoryButtons() {
        document.getElementById('btnUndo').disabled = this.undoStack.length === 0;
        document.getElementById('btnRedo').disabled = this.redoStack.length === 0;
    }

    recordHistory(group = null) {
        if (this.historyDepth) return;
        const current = this.snapshot();
        if (current === this.historyCurrent) return;
        const now = Date.now();
        if (this.historyCurrent !== null && !(group && group === this.historyGroup && now - this.historyTime < 500)) {
            this.undoStack.push(this.historyCurrent);
            if (this.undoStack.length > 50) this.undoStack.shift();
        }
        this.historyCurrent = current;
        this.historyGroup = group;
        this.historyTime = now;
        this.redoStack = [];
        this.updateHistoryButtons();
    }

    withHistory(action) {
        this.historyDepth++;
        try { return action(); }
        finally {
            if (--this.historyDepth === 0) this.recordHistory();
        }
    }

    restoreHistory(redo) {
        this.cancelCanvasGesture();
        const source = redo ? this.redoStack : this.undoStack;
        const destination = redo ? this.undoStack : this.redoStack;
        if (!source.length) return;
        this.hideContextMenu();
        destination.push(this.snapshot());
        if (destination.length > 50) destination.shift();
        const data = JSON.parse(source.pop());
        this.historyDepth++;
        try {
            this.graph.deserialize(data, this.catalog);
            this.elements.shaderName.value = data.name;
            this.historyCurrent = this.snapshot();
            this.historyGroup = null;
            this.updateCode();
            this.fitView();
        } finally { this.historyDepth--; this.updateHistoryButtons(); }
    }

    replaceGraph(data, name = data.name || this.elements.shaderName.value) {
        const raw = JSON.stringify(data);
        if (raw.length > 2000000) throw Error('Graph document exceeds size limit');
        const validated = JSON.parse(window.nativeGraph.validate(raw));
        this.withHistory(() => {
            this.cancelCanvasGesture();
            this.graph.deserialize(validated, this.catalog);
            this.elements.shaderName.value = name;
        });
        this.updateCode();
        this.fitView();
    }

    setupGraphListeners() {
        this.graph.on('changed', () => this.recordHistory(this.historyEditKey || null));
        this.graph.on('nodeAdded', (node) => {
            this.renderNode(node);
            this.updateCode();
        });
        this.graph.on('nodeRemoved', (node) => { this.removeNodeElement(node); this.updateSelection(); });
        this.graph.on('nodeMoved', (node) => { this.updateNodePosition(node); this.scheduleRecoverySave(); });
        this.graph.on('edgeAdded', (edge) => {
            this.renderEdge(edge);
            this.updateSelection();
            this.updateCode();
        });
        this.graph.on('edgeRemoved', (edge) => {
            this.removeEdgeElement(edge);
            this.updateSelection();
            this.updateCode();
        });
        this.graph.on('selectionChanged', () => this.updateSelection());
        this.graph.on('nodeValueChanged', ({node, portName}) => { this.syncValueControls(node, portName); this.updateCode(); });
    }

    // ============================================
    // Node Palette
    // ============================================
    renderNodePalette() {
        const container = this.elements.nodeCategories;
        container.innerHTML = '';

        for (const category of this.catalog.getCategories()) {
            const catEl = document.createElement('div');
            catEl.className = 'category';
            catEl.innerHTML = `
                <button class="category-header">
                    <span class="category-icon">${category.icon}</span>
                    <span>${category.name}</span>
                    <span class="category-arrow">▶</span>
                </button>
                <div class="category-nodes"></div>
            `;

            const header = catEl.querySelector('.category-header');
            const nodesContainer = catEl.querySelector('.category-nodes');

            header.addEventListener('click', () => {
                catEl.classList.toggle('expanded');
            });

            for (const node of category.nodes) {
                const nodeEl = document.createElement('div');
                nodeEl.className = 'node-item';
                nodeEl.draggable = true;
                nodeEl.dataset.nodeType = node.id;
                nodeEl.innerHTML = `
                    <span class="node-item-color" style="background: ${category.color}"></span>
                    <span>${node.name}</span>
                    ${ShaderCodeGenerator.isPreviewSupported(node) ? '' : '<span class="native-only-badge" title="Native OBS export only; no browser preview">OBS</span>'}
                `;

                nodeEl.addEventListener('dragstart', (e) => {
                    e.dataTransfer.setData('nodeType', node.id);
                    e.dataTransfer.effectAllowed = 'copy';
                });

                nodesContainer.appendChild(nodeEl);
            }

            container.appendChild(catEl);
        }

        // Expand first category by default
        container.querySelector('.category')?.classList.add('expanded');
    }

    filterNodes(query) {
        const categories = this.elements.nodeCategories.querySelectorAll('.category');
        const q = query.toLowerCase();

        categories.forEach(cat => {
            const nodes = cat.querySelectorAll('.node-item');
            let hasVisible = false;

            nodes.forEach(node => {
                const name = node.textContent.toLowerCase();
                const visible = (!q || name.includes(q)) && (!document.getElementById('previewOnly').checked || !node.querySelector('.native-only-badge'));
                node.style.display = visible ? '' : 'none';
                if (visible) hasVisible = true;
            });

            cat.style.display = hasVisible ? '' : 'none';
            if ((q || document.getElementById('previewOnly').checked) && hasVisible) cat.classList.add('expanded');
        });
    }

    // ============================================
    // Canvas Interaction
    // ============================================
    onCanvasMouseDown(e) {
        if (e.target === this.elements.canvasContainer || e.target === this.elements.nodesLayer) {
            if (e.button === 0) {
                // Left click - start panning
                this.canvas.isDragging = true;
                this.canvas.dragStart = { x: e.clientX, y: e.clientY };
                this.elements.canvasContainer.style.cursor = 'grabbing';
            }
            this.graph.deselectAll();
        }
    }

    onCanvasMouseMove(e) {
        if (this.canvas.isDragging) {
            const dx = e.clientX - this.canvas.dragStart.x;
            const dy = e.clientY - this.canvas.dragStart.y;
            this.canvas.offsetX += dx;
            this.canvas.offsetY += dy;
            this.canvas.dragStart = { x: e.clientX, y: e.clientY };
            this.updateCanvasTransform();
        }

        if (this.connecting.active) {
            this.updateTempConnection(e);
        }
    }

    onCanvasMouseUp(e) {
        this.canvas.isDragging = false;
        this.elements.canvasContainer.style.cursor = '';

        if (this.connecting.active) {
            this.endConnection(e);
        }
    }

    onCanvasWheel(e) {
        if (e.target.closest?.('input, button')) return;
        e.preventDefault();
        const delta = e.deltaY > 0 ? 0.9 : 1.1;
        this.zoom(delta, e.clientX, e.clientY);
    }

    zoom(factor, centerX, centerY) {
        const rect = this.elements.canvasContainer.getBoundingClientRect();
        const cx = centerX === undefined ? rect.width / 2 : centerX - rect.left;
        const cy = centerY === undefined ? rect.height / 2 : centerY - rect.top;

        const oldScale = this.canvas.scale;
        this.canvas.scale = Math.max(0.25, Math.min(2, this.canvas.scale * factor));
        
        // Adjust offset to zoom toward mouse
        const scaleChange = this.canvas.scale / oldScale;
        this.canvas.offsetX = cx - (cx - this.canvas.offsetX) * scaleChange;
        this.canvas.offsetY = cy - (cy - this.canvas.offsetY) * scaleChange;

        this.updateCanvasTransform();
    }

    updateCanvasTransform() {
        const transform = `translate(${this.canvas.offsetX}px, ${this.canvas.offsetY}px) scale(${this.canvas.scale})`;
        this.elements.nodesLayer.style.transform = transform;
        this.elements.connectionsLayer.style.transform = transform;
        this.elements.zoomLevel.textContent = `${Math.round(this.canvas.scale * 100)}%`;
        this.updateAllConnections();
    }

    fitView() {
        if (this.graph.nodes.size === 0) {
            this.canvas.scale = 1;
            this.canvas.offsetX = 0;
            this.canvas.offsetY = 0;
        } else {
            // Calculate bounding box of all nodes
            let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
            for (const node of this.graph.nodes.values()) {
                minX = Math.min(minX, node.position.x);
                minY = Math.min(minY, node.position.y);
                maxX = Math.max(maxX, node.position.x + 180);
                maxY = Math.max(maxY, node.position.y + 100);
            }

            const rect = this.elements.canvasContainer.getBoundingClientRect();
            const padding = 50;
            const scaleX = (rect.width - padding * 2) / (maxX - minX);
            const scaleY = (rect.height - padding * 2) / (maxY - minY);
            
            this.canvas.scale = Math.max(0.1, Math.min(1, scaleX, scaleY));
            this.canvas.offsetX = padding - minX * this.canvas.scale + (rect.width - (maxX - minX) * this.canvas.scale) / 2 - padding;
            this.canvas.offsetY = padding - minY * this.canvas.scale + (rect.height - (maxY - minY) * this.canvas.scale) / 2 - padding;
        }
        this.updateCanvasTransform();
    }

    // ============================================
    // Node Rendering
    // ============================================
    renderNode(node) {
        const el = document.createElement('div');
        el.className = 'node';
        el.id = `node-${node.id}`;
        el.style.left = `${node.position.x}px`;
        el.style.top = `${node.position.y}px`;

        const def = node.definition;
        el.setAttribute('data-category', def.categoryName);
        const color = def.categoryColor || '#6366f1';

        el.innerHTML = `
            <div class="node-header" style="background: linear-gradient(135deg, ${color}40, ${color}20)">
                <span class="node-icon">${this.getCategoryIcon(def.categoryName)}</span>
                <span class="node-title">${def.name}</span>
            </div>
            <div class="node-body">
                ${this.renderNodePorts(node)}
            </div>
        `;

        // Drag handling
        const header = el.querySelector('.node-header');
        header.addEventListener('mousedown', (e) => this.onNodeDragStart(e, node));

        // Port handling
        el.querySelectorAll('.port').forEach(port => {
            port.addEventListener('mousedown', (e) => this.onPortMouseDown(e, node, port));
        });

        el.querySelectorAll('.port-input').forEach(input => {
            for (const type of ['mousedown','click']) input.addEventListener(type, e => e.stopPropagation());
            input.addEventListener('input', () => this.editValue(node, input));
            input.addEventListener('blur', () => this.syncValueControls(node, input.dataset.port));
        });

        // Selection
        el.addEventListener('click', (e) => {
            e.stopPropagation();
            this.graph.selectNode(node.id, e.shiftKey);
        });

        // Context menu
        el.addEventListener('contextmenu', (e) => {
            e.preventDefault();
            e.stopPropagation();
            this.showContextMenu(e, node);
        });

        this.elements.nodesLayer.appendChild(el);
    }

    renderNodePorts(node) {
        const def = node.definition;
        let html = '';

        // Input ports
        for (const input of def.inputs || []) {
            const hasConnection = this.graph.getInputConnection(node.id, input.name);
            html += `
                <div class="port-row input">
                    <div class="port input ${hasConnection ? 'connected' : ''}" 
                         data-port="${input.name}" 
                         data-type="${input.type}"
                         data-direction="input"></div>
                    <span class="port-label">${input.label || input.name}</span>
                    ${input.type === 'float' ? `
                        <input type="number" class="port-input" 
                               value="${node.values[input.name] ?? input.default ?? 0}"
                               data-port="${input.name}" aria-label="${input.label || input.name}"
                               ${hasConnection ? 'hidden disabled' : ''} step="0.1">
                    ` : ''}
                </div>
            `;
        }

        // Output ports
        for (const output of def.outputs || []) {
            html += `
                <div class="port-row output">
                    <span class="port-label">${output.label || output.name}</span>
                    <div class="port output" 
                         data-port="${output.name}" 
                         data-type="${output.type}"
                         data-direction="output"></div>
                </div>
            `;
        }

        return html;
    }

    getCategoryIcon(categoryName) {
        const category = this.catalog.getCategories().find(c => c.name === categoryName);
        return category?.icon || '📦';
    }

    removeNodeElement(node) {
        const el = document.getElementById(`node-${node.id}`);
        if (el) el.remove();
        this.updateCode();
    }

    updateNodePosition(node) {
        const el = document.getElementById(`node-${node.id}`);
        if (el) {
            el.style.left = `${node.position.x}px`;
            el.style.top = `${node.position.y}px`;
        }
        this.updateAllConnections();
    }

    updateSelection() {
        document.querySelectorAll('.node').forEach(el => {
            const nodeId = el.id.replace('node-', '');
            el.classList.toggle('selected', this.graph.selectedNodes.has(nodeId));
        });

        // Update properties panel
        if (this.graph.selectedNodes.size === 1) {
            const nodeId = Array.from(this.graph.selectedNodes)[0];
            this.showNodeProperties(this.graph.getNode(nodeId));
        } else {
            this.elements.propertiesContent.innerHTML = '<p class="property-empty-state">Select a node to edit properties</p>';
        }
    }

    // ============================================
    // Node Dragging
    // ============================================
    onNodeDragStart(e, node) {
        if (e.button !== 0) return;
        e.stopPropagation();
        const startX = e.clientX;
        const startY = e.clientY;
        const startPos = { ...node.position };
        this.finishNodeDrag?.();
        const prior = this.snapshot();
        this.historyDepth++;

        const onMove = (e) => {
            const dx = (e.clientX - startX) / this.canvas.scale;
            const dy = (e.clientY - startY) / this.canvas.scale;
            this.graph.moveNode(node.id, {
                x: startPos.x + dx,
                y: startPos.y + dy
            });
        };

        const onUp = () => {
            document.removeEventListener('mousemove', onMove);
            document.removeEventListener('mouseup', onUp);
            window.removeEventListener('blur', onUp);
            this.finishNodeDrag = null;
            this.historyDepth--;
            if (prior !== this.snapshot()) this.recordHistory();
        };

        document.addEventListener('mousemove', onMove);
        this.finishNodeDrag = onUp;
        document.addEventListener('mouseup', onUp);
        window.addEventListener('blur', onUp);
    }

    // ============================================
    // Connections
    // ============================================
    onPortMouseDown(e, node, portEl) {
        if (e.button !== 0) return;
        e.stopPropagation();
        e.preventDefault();
        this.cancelCanvasGesture();

        const portName = portEl.dataset.port;
        const isOutput = portEl.dataset.direction === 'output';

        this.connecting = {
            active: true,
            fromNode: node.id,
            fromPort: portName,
            isOutput: isOutput,
            tempLine: null
        };

        // Create temporary line
        const line = document.createElementNS('http://www.w3.org/2000/svg', 'path');
        line.classList.add('connection', 'dragging');
        this.elements.connectionsLayer.appendChild(line);
        this.connecting.tempLine = line;
        this.updateTempConnection(e);
    }

    updateTempConnection(e) {
        if (!this.connecting.tempLine) return;

        const rect = this.elements.canvasContainer.getBoundingClientRect();
        const endX = (e.clientX - rect.left - this.canvas.offsetX) / this.canvas.scale;
        const endY = (e.clientY - rect.top - this.canvas.offsetY) / this.canvas.scale;

        const fromEl = document.querySelector(`#node-${this.connecting.fromNode} .port[data-port="${this.connecting.fromPort}"]`);
        if (!fromEl) return;

        const fromRect = fromEl.getBoundingClientRect();
        const startX = (fromRect.left + fromRect.width / 2 - rect.left - this.canvas.offsetX) / this.canvas.scale;
        const startY = (fromRect.top + fromRect.height / 2 - rect.top - this.canvas.offsetY) / this.canvas.scale;

        const path = this.connecting.isOutput
            ? this.createBezierPath(startX, startY, endX, endY)
            : this.createBezierPath(endX, endY, startX, startY);

        this.connecting.tempLine.setAttribute('d', path);
    }

    endConnection(e) {
        if (!this.connecting.active) return;

        // Find port under mouse
        const target = document.elementFromPoint(e.clientX, e.clientY);
        const portEl = target?.closest('.port');

        if (portEl) {
            const nodeEl = portEl.closest('.node');
            const toNodeId = nodeEl.id.replace('node-', '');
            const toPort = portEl.dataset.port;
            const toIsOutput = portEl.dataset.direction === 'output';

            // Connect if valid (output -> input)
            if (this.connecting.isOutput && !toIsOutput) {
                this.graph.connect(this.connecting.fromNode, this.connecting.fromPort, toNodeId, toPort);
            } else if (!this.connecting.isOutput && toIsOutput) {
                this.graph.connect(toNodeId, toPort, this.connecting.fromNode, this.connecting.fromPort);
            }
        }

        this.cancelCanvasGesture();
        this.updateCode();
    }

    cancelCanvasGesture() {
        this.finishNodeDrag?.();
        this.canvas.isDragging = false;
        this.elements.canvasContainer.style.cursor = '';
        this.connecting.tempLine?.remove();
        this.connecting = { active: false, fromNode: null, fromPort: null, isOutput: false, tempLine: null };
    }

    renderEdge(edge) {
        const path = document.createElementNS('http://www.w3.org/2000/svg', 'path');
        path.id = `edge-${edge.id}`;
        path.classList.add('connection');
        
        // Get type for color
        const fromNode = this.graph.getNode(edge.from.nodeId);
        const portDef = fromNode?.definition.outputs?.find(p => p.name === edge.from.port);
        if (portDef) {
            path.classList.add(portDef.type);
        }

        this.elements.connectionsLayer.appendChild(path);
        this.updateEdgePosition(edge);
        
        // Update port connected state
        this.updatePortStates();
    }

    removeEdgeElement(edge) {
        const el = document.getElementById(`edge-${edge.id}`);
        if (el) el.remove();
        this.updatePortStates();
    }

    updateEdgePosition(edge) {
        const path = document.getElementById(`edge-${edge.id}`);
        if (!path) return;

        const fromPort = document.querySelector(`#node-${edge.from.nodeId} .port[data-port="${edge.from.port}"]`);
        const toPort = document.querySelector(`#node-${edge.to.nodeId} .port[data-port="${edge.to.port}"]`);

        if (!fromPort || !toPort) return;

        const containerRect = this.elements.canvasContainer.getBoundingClientRect();
        
        const fromRect = fromPort.getBoundingClientRect();
        const toRect = toPort.getBoundingClientRect();

        const x1 = (fromRect.left + fromRect.width / 2 - containerRect.left - this.canvas.offsetX) / this.canvas.scale;
        const y1 = (fromRect.top + fromRect.height / 2 - containerRect.top - this.canvas.offsetY) / this.canvas.scale;
        const x2 = (toRect.left + toRect.width / 2 - containerRect.left - this.canvas.offsetX) / this.canvas.scale;
        const y2 = (toRect.top + toRect.height / 2 - containerRect.top - this.canvas.offsetY) / this.canvas.scale;

        path.setAttribute('d', this.createBezierPath(x1, y1, x2, y2));
    }

    updateAllConnections() {
        for (const edge of this.graph.edges) {
            this.updateEdgePosition(edge);
        }
    }

    updatePortStates() {
        document.querySelectorAll('.port.input').forEach(port => {
            const nodeId = port.closest('.node').id.replace('node-', '');
            const portName = port.dataset.port;
            const hasConnection = this.graph.getInputConnection(nodeId, portName);
            port.classList.toggle('connected', !!hasConnection);
            const input = port.closest('.port-row').querySelector('.port-input');
            if (input) input.hidden = input.disabled = Boolean(hasConnection);
        });
    }

    createBezierPath(x1, y1, x2, y2) {
        const dx = Math.abs(x2 - x1);
        const controlOffset = Math.max(50, dx * 0.5);
        return `M ${x1} ${y1} C ${x1 + controlOffset} ${y1}, ${x2 - controlOffset} ${y2}, ${x2} ${y2}`;
    }

    // ============================================
    // Properties Panel
    // ============================================
    showNodeProperties(node) {
        const def = node.definition;
        let html = `<h4 style="margin-bottom: 12px; font-size: 13px;">${def.name}</h4>`;

        for (const input of def.inputs || []) {
            const value = node.values[input.name] ?? input.default ?? 0;
            const hasConnection = this.graph.getInputConnection(node.id, input.name);

            if (hasConnection) {
                html += `
                    <div class="property-row">
                        <label class="property-label">${input.label || input.name}</label>
                        <span style="color: var(--text-muted); font-size: 11px;">Connected</span>
                    </div>
                `;
            } else if (input.type === 'bool') {
                html += `<label class="property-row"><span class="property-label">${input.label || input.name}</span>
                    <input type="checkbox" class="property-checkbox" data-port="${input.name}" ${value ? 'checked' : ''}></label>`;
            } else if (/^float[234]$/.test(input.type)) {
                const components = this.vectorComponents(value, input.type);
                html += `<div class="property-label">${input.label || input.name}</div><div class="property-vector">` +
                    components.map(([key, number]) => `<label>${key.toUpperCase()}<input class="property-input" type="number"
                    data-port="${input.name}" data-component="${key}" value="${number}" step="0.1"></label>`).join('') + '</div>';
            } else if (input.type === 'float') {
                html += `
                    <div class="property-row">
                        <label class="property-label">${input.label || input.name}</label>
                        <input type="number" class="property-input" 
                               value="${value}"
                               data-node="${node.id}"
                               data-port="${input.name}"
                               step="0.1"
                               ${input.min !== undefined ? `min="${input.min}"` : ''}
                               ${input.max !== undefined ? `max="${input.max}"` : ''}>
                    </div>
                    ${input.min !== undefined && input.max !== undefined ? `
                        <input type="range" class="property-slider"
                               value="${value}"
                               data-node="${node.id}"
                               data-port="${input.name}"
                               min="${input.min}" max="${input.max}" step="0.01">
                    ` : ''}
                `;
            } else if (input.type === 'int') {
                html += `
                    <div class="property-row">
                        <label class="property-label">${input.label || input.name}</label>
                        <input type="number" class="property-input" 
                               value="${Math.floor(value)}"
                               data-node="${node.id}"
                               data-port="${input.name}"
                               step="1"
                               ${input.min !== undefined ? `min="${input.min}"` : ''}
                               ${input.max !== undefined ? `max="${input.max}"` : ''}>
                    </div>
                `;
            }
        }

        this.elements.propertiesContent.innerHTML = html;

        this.elements.propertiesContent.querySelectorAll('input').forEach(el => {
            el.addEventListener('input', () => this.editValue(node, el));
            el.addEventListener('blur', () => this.syncValueControls(node, el.dataset.port));
        });
    }

    vectorComponents(value, type) {
        const count = Number(type.slice(-1));
        const axes = ['x','y','z','w'], channels = ['r','g','b','a'];
        return axes.slice(0,count).map((key,i) => {
            const raw = typeof value === 'object' && value !== null ? value[key] ?? value[channels[i]] : (i === 3 ? 1 : value);
            return [key, Number.isFinite(raw) ? raw : (i === 3 ? 1 : 0)];
        });
    }

    editValue(node, el) {
        const port = el.dataset.port;
        if (this.graph.getInputConnection(node.id, port)) return;
        const def = node.definition.inputs.find(input => input.name === port);
        if (!def) return;
        let value = el.type === 'checkbox' ? el.checked : el.valueAsNumber;
        if (typeof value === 'number' && (!Number.isFinite(value) || Math.abs(value) > 1e9)) return;
        if (def.type === 'int') value = Math.trunc(value);
        if (el.dataset.component) {
            value = { ...Object.fromEntries(this.vectorComponents(node.values[port] ?? def.default, def.type)), [el.dataset.component]: value };
        }
        this.editingControl = el;
        this.historyEditKey = 'value:'+node.id+':'+port;
        try { this.graph.setNodeValue(node.id, port, value); }
        finally { this.editingControl = null; this.historyEditKey = null; }
    }

    syncValueControls(node, port) {
        const controls = [...(document.getElementById('node-'+node.id)?.querySelectorAll('.port-input') || [])];
        if (this.graph.selectedNodes.size === 1 && this.graph.selectedNodes.has(node.id))
            controls.push(...this.elements.propertiesContent.querySelectorAll('input'));
        const def = node.definition.inputs.find(i=>i.name===port);
        const value = node.values[port] ?? def?.default ?? 0;
        for (const el of controls) {
            if (el.dataset.port !== port || el === this.editingControl) continue;
            if (el.type === 'checkbox') el.checked = Boolean(value);
            else if (el.dataset.component) el.value = this.vectorComponents(value,node.definition.inputs.find(i=>i.name===port).type).find(([key])=>key===el.dataset.component)[1];
            else el.value = value;
        }
    }

    // ============================================
    // Context Menu
    // ============================================
    showContextMenu(e, node) {
        const menu = this.elements.contextMenu;
        menu.style.left = `${e.clientX}px`;
        menu.style.top = `${e.clientY}px`;
        menu.classList.add('visible');

        menu.onclick = (evt) => {
            const action = evt.target.dataset?.action;
            if (action === 'delete') {
                this.graph.removeNode(node.id);
            } else if (action === 'duplicate') {
                this.duplicateNode(node);
            } else if (action === 'disconnect') {
                this.disconnectNode(node);
            }
            this.hideContextMenu();
        };
    }

    hideContextMenu() {
        this.elements.contextMenu.classList.remove('visible');
    }

    duplicateNode(node) {
        this.withHistory(() => {
            const newNode = this.graph.addNode(node.type, {x: node.position.x+30,y: node.position.y+30}, this.catalog);
            if (newNode) {
                for (const [key,value] of Object.entries(node.values))
                    this.graph.setNodeValue(newNode.id,key,JSON.parse(JSON.stringify(value)));
                this.graph.selectNode(newNode.id);
            }
        });
    }

    disconnectNode(node) {
        this.withHistory(() => {
            for (const edge of [...this.graph.edges])
                if (edge.from.nodeId === node.id || edge.to.nodeId === node.id) this.graph.disconnect(edge.id);
        });
    }

    // ============================================
    // Drag & Drop from Palette
    // ============================================
    setupDragDrop() {
        this.elements.canvasContainer.addEventListener('dragover', (e) => {
            e.preventDefault();
            e.dataTransfer.dropEffect = 'copy';
        });

        this.elements.canvasContainer.addEventListener('drop', (e) => {
            e.preventDefault();
            const nodeType = e.dataTransfer.getData('nodeType');
            if (!nodeType) return;

            const rect = this.elements.canvasContainer.getBoundingClientRect();
            const x = (e.clientX - rect.left - this.canvas.offsetX) / this.canvas.scale;
            const y = (e.clientY - rect.top - this.canvas.offsetY) / this.canvas.scale;

            this.graph.addNode(nodeType, { x, y }, this.catalog);
            this.updateCode();
        });
    }

    // ============================================
    // Code Generation
    // ============================================
    updateCode() {
        const code = this.codegen.generate(this.graph);
        this.elements.codePreview.querySelector('code').textContent = code;
        
        this.updatePreview();
        this.scheduleRecoverySave();
    }

    showPreviewMessage(message) {
        const overlay = this.elements.previewOverlay;
        overlay.querySelector('span').textContent = message;
        overlay.classList.remove('hidden');
    }

    updatePreview() {
        if (!this.previewRenderer) {
            this.showPreviewMessage(this.previewError || 'WebGL2 preview unavailable');
            return;
        }
        if (!this.graph.getOutputNode()) {
            this.previewRenderer.clear();
            this.showPreviewMessage('Add a Final Output node to preview');
            return;
        }
        try {
            const source = this.codegen.buildPreviewShader(this.graph);
            this.previewRenderer.setShader(source);
            this.elements.previewOverlay.classList.add('hidden');
        } catch (error) {
            this.previewRenderer.clear();
            this.showPreviewMessage(error.message || 'Preview compilation failed');
        }
    }

    copyCode() {
        const code = this.codegen.generate(this.graph);
        if (!navigator.clipboard) { this.showToast('Clipboard unavailable; select and copy the generated code.', 'error'); return; }
        navigator.clipboard.writeText(code).then(() => {
            this.showToast('Code copied to clipboard!', 'success');
        }).catch(() => this.showToast('Clipboard access failed; select and copy the generated code.', 'error'));
    }

    // ============================================
    // File Operations
    // ============================================
    newGraph() {
        if (this.graph.nodes.size > 0) {
            if (!confirm('Create new graph? Unsaved changes will be lost.')) return;
        }
        this.replaceGraph({version:1,nodes:[],edges:[]},'Untitled Shader');
        this.updateCode();
        this.fitView();
        this.showToast('New graph created', 'success');
    }

    saveGraph() {
        const data = {
            name: this.elements.shaderName.value,
            ...this.graph.serialize()
        };
        const json = JSON.stringify(data, null, 2);
        const blob = new Blob([json], { type: 'application/json' });
        const url = URL.createObjectURL(blob);
        
        const a = document.createElement('a');
        a.href = url;
        a.download = `${this.elements.shaderName.value.replace(/\s+/g, '_')}.hsgraph`;
        a.click();
        
        URL.revokeObjectURL(url);
        this.showToast('Graph saved!', 'success');
    }

    loadGraph() {
        document.getElementById('fileInput').click();
    }

    handleFileLoad(e) {
        const file = e.target.files[0];
        if (!file) return;
        if (file.size > 2000000) { this.showToast('Graph file exceeds size limit', 'error'); e.target.value = ''; return; }

        const reader = new FileReader();
        reader.onload = (evt) => {
            try {
                const data = JSON.parse(evt.target.result);
                this.replaceGraph(data, data.name || 'Loaded Shader');
                this.updateCode();
                this.fitView();
                this.showToast('Graph loaded!', 'success');
            } catch (err) {
                this.showToast('Failed to load graph: ' + err.message, 'error');
            }
        };
        reader.readAsText(file);
        e.target.value = '';
    }

    exportShader() {
        const code = this.codegen.generate(this.graph);
        const blob = new Blob([code], { type: 'text/plain' });
        const url = URL.createObjectURL(blob);
        
        const a = document.createElement('a');
        a.href = url;
        a.download = `${this.elements.shaderName.value.replace(/\s+/g, '_')}.effect`;
        a.click();
        
        URL.revokeObjectURL(url);
        this.showToast('Shader exported!', 'success');
    }

    // ============================================
    // Keyboard Shortcuts
    // ============================================
    onKeyDown(e) {
        if (e.target?.closest?.('input, textarea, select, [contenteditable]')) return;
        // Delete selected
        if (e.key === 'Delete' || e.key === 'Backspace') {
            e.preventDefault();
            this.withHistory(() => { for (const nodeId of [...this.graph.selectedNodes]) this.graph.removeNode(nodeId); });
        }

        if ((e.ctrlKey || e.metaKey) && ['z','y'].includes(e.key.toLowerCase())) {
            e.preventDefault();
            this.restoreHistory(e.key.toLowerCase() === 'y' || e.shiftKey);
            return;
        }
        // Ctrl+S - Save
        if (e.ctrlKey && e.key === 's') {
            e.preventDefault();
            this.saveGraph();
        }

        // Ctrl+E - Export
        if (e.ctrlKey && e.key === 'e') {
            e.preventDefault();
            this.exportShader();
        }

        // Escape - Deselect
        if (e.key === 'Escape') {
            this.graph.deselectAll();
            this.hideContextMenu();
            if (this.connecting.active) {
                if (this.connecting.tempLine) this.connecting.tempLine.remove();
                this.connecting = { active: false, fromNode: null, fromPort: null, isOutput: false, tempLine: null };
            }
        }
    }

    // ============================================
    // Toast Notifications
    // ============================================
    showToast(message, type = 'info') {
        const toast = document.createElement('div');
        toast.className = `toast ${type}`;
        toast.textContent = message;
        this.elements.toastContainer.appendChild(toast);

        setTimeout(() => {
            toast.style.opacity = '0';
            setTimeout(() => toast.remove(), 300);
        }, 3000);
    }
}

// Initialize app when DOM is ready
document.addEventListener('DOMContentLoaded', () => {
    window.app = new ShaderBuilderApp();
    window.app.setupDragDrop();
    
    // Add some default nodes for demo
    {
        const uvNode = window.app.graph.addNode('input_uv', { x: 100, y: 150 }, window.app.catalog);
        const timeNode = window.app.graph.addNode('input_time', { x: 100, y: 50 }, window.app.catalog);
        const swirlNode = window.app.graph.addNode('distort_swirl', { x: 350, y: 100 }, window.app.catalog);
        const sampleNode = window.app.graph.addNode('tex_sample', { x: 600, y: 100 }, window.app.catalog);
        const outputNode = window.app.graph.addNode('output_color', { x: 850, y: 100 }, window.app.catalog);

        // Connect demo nodes
        if (uvNode && swirlNode) {
            window.app.graph.connect(uvNode.id, 'output', swirlNode.id, 'uv');
        }
        if (swirlNode && sampleNode) {
            window.app.graph.connect(swirlNode.id, 'result', sampleNode.id, 'uv');
        }
        if (sampleNode && outputNode) {
            window.app.graph.connect(sampleNode.id, 'result', outputNode.id, 'color');
        }

        window.app.updateCode();
        window.app.fitView();
        window.app.resetHistory();
    }
    
    // ============================================
    // Qt WebChannel Integration (OBS Dock Mode)
    // ============================================
    initQtWebChannel();
});

/**
 * Initialize Qt WebChannel for communication with OBS
 * This enables native export when running inside the OBS dock
 */
function initQtWebChannel() {
    // Check if running inside Qt WebEngine
    if (typeof qt === 'undefined' || !qt.webChannelTransport) {
        console.log('[ShaderBuilder] Running in standalone mode (no Qt WebChannel)');
        return;
    }
    
    console.log('[ShaderBuilder] Qt WebChannel detected, initializing bridge...');
    
    // Load QWebChannel library
    const script = document.createElement('script');
    script.src = 'qrc:///qtwebchannel/qwebchannel.js';
    script.onload = () => {
        new QWebChannel(qt.webChannelTransport, function(channel) {
            window.shaderBridge = channel.objects.bridge;
            window.app.updateAIAvailability();
            
            if (window.shaderBridge) {
                console.log('[ShaderBuilder] Bridge connected to OBS!');
                console.log('[ShaderBuilder] Data path:', window.shaderBridge.dataPath);
                
                // Update UI to show OBS mode
                document.body.classList.add('obs-mode');
                
                // Add "Export to OBS" indicator
                const exportBtn = document.getElementById('btnExport');
                if (exportBtn) {
                    exportBtn.textContent = '📤 Export to OBS';
                    exportBtn.title = 'Export shader directly to hypershader plugin';
                }
                
                // Listen for shader saved events
                window.shaderBridge.shaderSaved.connect(function(path, success) {
                    if (success) {
                        window.app.showToast(`Shader saved to OBS: ${path}`, 'success');
                        window.app.clearRecoveryDraft();
                    } else {
                        window.app.showToast(`Failed to save shader: ${path}`, 'error');
                    }
                });

                const recoveredIds = window.shaderBridge.getRecoveredDraftIds();
                if (recoveredIds && recoveredIds.length > 0) {
                    const draftId = recoveredIds[0];
                    const payload = window.shaderBridge.loadRecoveredDraft(draftId);
                    if (payload) {
                        try {
                            const data = JSON.parse(payload);
                            window.app.showToast('Recovered shader draft available', 'info');
                            if (confirm('A recovered shader draft was found. Restore it?')) {
                                window.app.replaceGraph(data, data.name || 'Recovered Shader');
                                window.app.recoveryDraftId = draftId;
                                window.app.updateCode();
                                window.app.fitView();
                                window.app.showToast('Recovered unsaved shader draft', 'success');
                            }
                        } catch (err) {
                            console.warn('[ShaderBuilder] Failed to restore recovered draft:', err);
                        }
                    }
                }

                // Theme synchronization
                const updateTheme = (css) => {
                    let styleEl = document.getElementById('obs-theme-styles');
                    if (!styleEl) {
                        styleEl = document.createElement('style');
                        styleEl.id = 'obs-theme-styles';
                        document.head.appendChild(styleEl);
                    }
                    styleEl.textContent = css;
                    console.log('[ShaderBuilder] Theme applied from OBS');
                };

                window.shaderBridge.themeChanged.connect(updateTheme);
            }
        });
    };
    script.onerror = () => {
        console.warn('[ShaderBuilder] Failed to load QWebChannel, using fallback');
    };
    document.head.appendChild(script);
}

/**
 * Override export function when in OBS mode
 * Called from ShaderBuilderApp.exportShader()
 */
ShaderBuilderApp.prototype.exportShaderNative = function() {
    if (window.shaderBridge) {
        const code = this.codegen.generate(this.graph);
        const name = this.elements.shaderName.value || 'custom_shader';
        
        // Use native bridge to save directly to OBS data directory
        window.shaderBridge.exportShader(code, name);
        window.shaderBridge.log('Shader exported: ' + name, 0);
    } else {
        // Fallback to download
        this.exportShader();
    }
};

// Patch the export button to use native export when available
const originalExportShader = ShaderBuilderApp.prototype.exportShader;
ShaderBuilderApp.prototype.exportShader = function() {
    if (window.shaderBridge) {
        this.exportShaderNative();
    } else {
        originalExportShader.call(this);
    }
};
