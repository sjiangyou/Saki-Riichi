import { defineConfig } from "vite";

export default defineConfig({
    publicDir: "resources",
    build: {
        outDir: "../build/web",
        emptyOutDir: true
    },
    server: {
        proxy: {
            "/api": "http://127.0.0.1:8080"
        }
    }
});
