// Worker bindings (mirrors [vars] in wrangler.toml).
declare namespace Cloudflare {
  interface Env {
    FW_BETA_VERSION: string;
    FW_STABLE_VERSION: string;
    FW_REPO: string;
    FW_BETA_SHA256: string;
    FW_STABLE_SHA256: string;
    ALLOW_MOCK: string;
  }
}
