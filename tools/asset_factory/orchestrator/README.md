# Asset Factory Orchestrator

Lightweight FastAPI task runner (filesystem store under `.build/asset_factory/_tasks/`).

```powershell
pip install -r tools/asset_factory/orchestrator/requirements.txt
python -m uvicorn app:app --app-dir tools/asset_factory/orchestrator --port 8765
```

```http
POST /api/assets
{"asset_id":"france_knight","publish":false}

GET  /api/tasks/{id}
POST /api/tasks/{id}/retry
GET  /api/assets/{id}/versions
GET  /api/assets/{id}/reports
POST /api/assets/{id}/publish
```

Or use `Scripts/AssetFactory.ps1 -Pipeline` without the HTTP server.
