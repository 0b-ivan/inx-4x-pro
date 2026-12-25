#pragma once

class WebServer;

// /api/ntfy: Zugang lesen (ohne Token), speichern und testen.
void registerNtfyWebRoutes(WebServer& server);
