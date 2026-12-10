import type { Metadata } from "next";
import { hasValidSession } from "@/lib/auth";
import AutomaticClassroomRush from "./_components/AutomaticClassroomRush";
import LoginForm from "./_components/LoginForm";

export const metadata: Metadata = {
  title: "Automatic Classroom Rush",
};

export const dynamic = "force-dynamic";

export default async function Home() {
  const authed = await hasValidSession();
  return (
    <main className="container">
      {authed ? <AutomaticClassroomRush /> : <LoginForm />}
    </main>
  );
}
