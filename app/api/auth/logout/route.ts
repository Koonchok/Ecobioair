import { cookies } from "next/headers";
import { SESSION_COOKIE } from "@/lib/config";
import { error, json, sameOrigin } from "@/lib/http";

export async function POST(req: Request) {
  if (!sameOrigin(req)) return error(403, "Bad origin");
  const store = await cookies();
  store.delete(SESSION_COOKIE);
  return json({ success: true });
}
